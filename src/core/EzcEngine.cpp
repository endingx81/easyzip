#include "EzcEngine.h"
#include "PathHelper.h"
#include "PasswordDlg.h"
#include <bcrypt.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")

namespace EasyZip
{
    namespace
    {
        constexpr uint64_t kHeaderSize = 163;
        constexpr uint64_t kTrailerSize = 32;
        constexpr uint64_t kOverhead = kHeaderSize + kTrailerSize; // 195
        constexpr size_t kChunkSize = 1024 * 1024; // multiple of the AES block size

        struct EzcHeader
        {
            uint8_t checkField[8] = {}; // obfuscated CRC32 hex, file offset 59
            uint8_t iv[16] = {};
            uint8_t salt[16] = {};
            uint8_t passwordHash[64] = {}; // SHA-512(password ACP || salt)
            uint64_t cipherSize = 0;
            uint8_t trailer[32] = {}; // AES-CBC(key, iv, SHA-1(plain) + padding)
        };

        // ---- CRC32 (zlib polynomial), chained like EasyCrypt does ----
        uint32_t Crc32Update(uint32_t crc, const uint8_t* data, size_t len)
        {
            static const std::array<uint32_t, 256> table = [] {
                std::array<uint32_t, 256> t = {};
                for (uint32_t n = 0; n < 256; ++n)
                {
                    uint32_t c = n;
                    for (int k = 0; k < 8; ++k)
                        c = (c & 1) ? (0xEDB88320u ^ (c >> 1)) : (c >> 1);
                    t[n] = c;
                }
                return t;
            }();

            uint32_t c = crc ^ 0xFFFFFFFFu;
            for (size_t i = 0; i < len; ++i)
                c = table[(c ^ data[i]) & 0xFF] ^ (c >> 8);
            return c ^ 0xFFFFFFFFu;
        }

        // EasyCrypt stores sprintf("%08X", crc) at offset 59 after a rolling
        // XOR obfuscation. This is the exact inverse of that transform.
        bool DecodeCheckField(const uint8_t field[8], uint32_t& outCrc)
        {
            uint8_t b[8];
            std::memcpy(b, field, 8);
            // The rolling state is seeded from the encoded first byte.
            int32_t edx = static_cast<int32_t>(b[0] * 0xCE6Du - 0x1A32B988u);
            b[0] ^= 0x1C;
            for (int i = 1; i < 8; ++i)
            {
                // The rolling state advances on the encoded byte, so keep it
                // before XORing the plain hex digit back out.
                uint8_t encoded = b[i];
                b[i] ^= static_cast<uint8_t>(edx >> 8);
                if (i < 7)
                {
                    uint32_t eax = static_cast<uint32_t>(encoded) + static_cast<uint32_t>(edx);
                    edx = static_cast<int32_t>(eax * 0xCE6Du + 0x58BFu);
                }
            }

            uint32_t value = 0;
            for (int i = 0; i < 8; ++i)
            {
                value <<= 4;
                if (b[i] >= '0' && b[i] <= '9') value |= static_cast<uint32_t>(b[i] - '0');
                else if (b[i] >= 'A' && b[i] <= 'F') value |= static_cast<uint32_t>(b[i] - 'A' + 10);
                else return false;
            }
            outCrc = value;
            return true;
        }

        // ---- BCrypt helpers ----
        bool Sha512(const uint8_t* data, size_t len, uint8_t out[64])
        {
            return BCryptHash(BCRYPT_SHA512_ALG_HANDLE, nullptr, 0,
                              const_cast<PUCHAR>(data), static_cast<ULONG>(len),
                              out, 64) >= 0;
        }

        struct AesKey
        {
            BCRYPT_ALG_HANDLE alg = nullptr;
            BCRYPT_KEY_HANDLE key = nullptr;
            std::vector<uint8_t> keyObject;

            ~AesKey()
            {
                if (key) BCryptDestroyKey(key);
                if (alg) BCryptCloseAlgorithmProvider(alg, 0);
            }

            bool Init(const uint8_t keyBytes[32])
            {
                if (BCryptOpenAlgorithmProvider(&alg, BCRYPT_AES_ALGORITHM, nullptr, 0) < 0)
                    return false;
                if (BCryptSetProperty(alg, BCRYPT_CHAINING_MODE,
                                      reinterpret_cast<PUCHAR>(const_cast<wchar_t*>(BCRYPT_CHAIN_MODE_CBC)),
                                      sizeof(BCRYPT_CHAIN_MODE_CBC), 0) < 0)
                    return false;

                DWORD objLen = 0, result = 0;
                if (BCryptGetProperty(alg, BCRYPT_OBJECT_LENGTH,
                                      reinterpret_cast<PUCHAR>(&objLen), sizeof(objLen), &result, 0) < 0)
                    return false;
                keyObject.resize(objLen);
                return BCryptGenerateSymmetricKey(alg, &key, keyObject.data(), objLen,
                                                  const_cast<PUCHAR>(keyBytes), 32, 0) >= 0;
            }

            // In-place CBC decrypt; iv is updated to the chaining value.
            bool Decrypt(uint8_t* data, size_t len, uint8_t iv[16])
            {
                ULONG done = 0;
                return BCryptDecrypt(key, data, static_cast<ULONG>(len), nullptr,
                                     iv, 16, data, static_cast<ULONG>(len), &done, 0) >= 0 &&
                       done == len;
            }
        };

        struct Sha1
        {
            BCRYPT_HASH_HANDLE hash = nullptr;
            std::vector<uint8_t> hashObject;

            ~Sha1()
            {
                if (hash) BCryptDestroyHash(hash);
            }

            bool Init()
            {
                DWORD objLen = 0, result = 0;
                if (BCryptGetProperty(BCRYPT_SHA1_ALG_HANDLE, BCRYPT_OBJECT_LENGTH,
                                      reinterpret_cast<PUCHAR>(&objLen), sizeof(objLen), &result, 0) < 0)
                    return false;
                hashObject.resize(objLen);
                return BCryptCreateHash(BCRYPT_SHA1_ALG_HANDLE, &hash,
                                        hashObject.data(), objLen, nullptr, 0, 0) >= 0;
            }

            bool Update(const uint8_t* data, size_t len)
            {
                return len == 0 ||
                       BCryptHashData(hash, const_cast<PUCHAR>(data), static_cast<ULONG>(len), 0) >= 0;
            }

            bool Finish(uint8_t out[20])
            {
                return BCryptFinishHash(hash, out, 20, 0) >= 0;
            }
        };

        // EasyCrypt hashes the password after WideCharToMultiByte(CP_ACP),
        // so a Korean password is hashed as CP949 bytes on Korean Windows.
        // EasyZip passwords travel as UTF-8; convert back through wide.
        std::string PasswordToAcp(const std::string& utf8Password)
        {
            std::wstring wide = PathHelper::Utf8ToWide(utf8Password);
            if (wide.empty()) return std::string();
            int len = WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, nullptr, 0, nullptr, nullptr);
            if (len <= 1) return std::string();
            std::string acp(static_cast<size_t>(len - 1), '\0');
            WideCharToMultiByte(CP_ACP, 0, wide.c_str(), -1, acp.data(), len, nullptr, nullptr);
            return acp;
        }

        bool ReadExact(HANDLE hFile, void* buf, DWORD len)
        {
            DWORD done = 0;
            return ReadFile(hFile, buf, len, &done, nullptr) && done == len;
        }

        // Parses and validates the fixed header/trailer. The file handle is
        // left positioned at the start of the ciphertext (offset 163).
        bool ReadHeader(HANDLE hFile, EzcHeader& header, std::wstring& outError)
        {
            LARGE_INTEGER fileSize = {};
            if (!GetFileSizeEx(hFile, &fileSize) ||
                fileSize.QuadPart < static_cast<LONGLONG>(kOverhead) ||
                ((static_cast<uint64_t>(fileSize.QuadPart) - kOverhead) % 16) != 0)
            {
                outError = L"EasyCrypt(.ezc) 파일이 아니거나 파일이 손상되었습니다.";
                return false;
            }
            header.cipherSize = static_cast<uint64_t>(fileSize.QuadPart) - kOverhead;

            uint8_t head[kHeaderSize] = {};
            LARGE_INTEGER zero = {};
            if (!SetFilePointerEx(hFile, zero, nullptr, FILE_BEGIN) ||
                !ReadExact(hFile, head, static_cast<DWORD>(kHeaderSize)))
            {
                outError = L"파일을 읽을 수 없습니다.";
                return false;
            }

            if (head[0] != 'E' || head[1] != 'Z' || head[2] != 'C')
            {
                outError = L"EasyCrypt(.ezc) 파일이 아닙니다.";
                return false;
            }
            // EasyCrypt itself accepts major versions 2 and 3 only.
            int major = head[3] & 0x0F;
            if (major < 2 || major > 3)
            {
                outError = L"지원하지 않는 EasyCrypt 버전의 파일입니다.";
                return false;
            }

            std::memcpy(header.checkField, head + 59, 8);
            std::memcpy(header.iv, head + 67, 16);
            std::memcpy(header.salt, head + 83, 16);
            std::memcpy(header.passwordHash, head + 99, 64);

            LARGE_INTEGER trailerPos = {};
            trailerPos.QuadPart = static_cast<LONGLONG>(kHeaderSize + header.cipherSize);
            if (!SetFilePointerEx(hFile, trailerPos, nullptr, FILE_BEGIN) ||
                !ReadExact(hFile, header.trailer, static_cast<DWORD>(kTrailerSize)))
            {
                outError = L"파일을 읽을 수 없습니다.";
                return false;
            }

            LARGE_INTEGER cipherPos = {};
            cipherPos.QuadPart = static_cast<LONGLONG>(kHeaderSize);
            if (!SetFilePointerEx(hFile, cipherPos, nullptr, FILE_BEGIN))
            {
                outError = L"파일을 읽을 수 없습니다.";
                return false;
            }
            return true;
        }

        // Verifies a candidate password against the stored SHA-512.
        // On success outKey holds the AES key (first 32 hash bytes).
        bool VerifyPassword(const EzcHeader& header, const std::string& utf8Password, uint8_t outKey[32])
        {
            std::string acp = PasswordToAcp(utf8Password);
            std::vector<uint8_t> msg(acp.begin(), acp.end());
            msg.insert(msg.end(), header.salt, header.salt + 16);

            uint8_t hash[64] = {};
            if (!Sha512(msg.data(), msg.size(), hash))
                return false;
            if (std::memcmp(hash, header.passwordHash, 64) != 0)
                return false;
            std::memcpy(outKey, hash, 32);
            return true;
        }

        // Resolves a correct password: tries the default first, then prompts
        // (re-prompting after a wrong entry, like the libarchive callback).
        // Returns false only when the user cancels the prompt.
        bool ResolvePassword(
            const EzcHeader& header,
            const std::wstring& archivePath,
            HWND hWndOwner,
            const std::string& defaultPassphrase,
            std::string& outPassword,
            uint8_t outKey[32])
        {
            if (!defaultPassphrase.empty() && VerifyPassword(header, defaultPassphrase, outKey))
            {
                outPassword = defaultPassphrase;
                return true;
            }

            HWND hParent = hWndOwner ? hWndOwner : GetActiveWindow();
            while (true)
            {
                std::string input;
                if (!PasswordDlg::Prompt(hParent, archivePath, input))
                    return false;
                if (VerifyPassword(header, input, outKey))
                {
                    outPassword = input;
                    return true;
                }
                // Wrong password: prompt again.
            }
        }

        struct DecryptResult
        {
            bool ok = false;
            bool canceled = false;
            uint64_t plainSize = 0;
            std::wstring error;
        };

        // Streams the ciphertext, decrypting to hOut (INVALID_HANDLE_VALUE to
        // only verify), and checks padding, the SHA-1 trailer and the CRC
        // check value. The file handle must be at the ciphertext start.
        DecryptResult DecryptStream(
            HANDLE hFile,
            const EzcHeader& header,
            const uint8_t keyBytes[32],
            HANDLE hOut,
            const std::wstring& entryName,
            ProgressCallback onProgress,
            CancelCallback isCanceled)
        {
            DecryptResult result;

            AesKey aes;
            Sha1 sha1;
            if (!aes.Init(keyBytes) || !sha1.Init())
            {
                result.error = L"암호화 모듈을 초기화할 수 없습니다.";
                return result;
            }

            uint32_t crc = 0;
            crc = Crc32Update(crc, header.iv, 16);
            crc = Crc32Update(crc, header.salt, 16);
            crc = Crc32Update(crc, header.passwordHash, 64);

            uint8_t iv[16];
            std::memcpy(iv, header.iv, 16);

            std::vector<uint8_t> buffer(kChunkSize);
            uint64_t remaining = header.cipherSize;
            uint64_t processed = 0;
            auto startTime = std::chrono::steady_clock::now();
            auto lastReport = startTime;

            while (remaining > 0)
            {
                if (isCanceled && isCanceled())
                {
                    result.canceled = true;
                    result.error = L"사용자에 의해 작업이 취소되었습니다.";
                    return result;
                }

                size_t chunk = static_cast<size_t>(std::min<uint64_t>(remaining, kChunkSize));
                if (!ReadExact(hFile, buffer.data(), static_cast<DWORD>(chunk)))
                {
                    result.error = L"파일을 읽을 수 없습니다.";
                    return result;
                }
                crc = Crc32Update(crc, buffer.data(), chunk);

                if (!aes.Decrypt(buffer.data(), chunk, iv))
                {
                    result.error = L"복호화에 실패했습니다. 파일이 손상되었을 수 있습니다.";
                    return result;
                }

                size_t plainChunk = chunk;
                bool isLast = (chunk == remaining);
                if (isLast)
                {
                    uint8_t pad = buffer[chunk - 1];
                    if (pad < 1 || pad > 16 || pad > chunk)
                    {
                        result.error = L"복호화에 실패했습니다. 파일이 손상되었을 수 있습니다.";
                        return result;
                    }
                    for (size_t i = chunk - pad; i < chunk; ++i)
                    {
                        if (buffer[i] != pad)
                        {
                            result.error = L"복호화에 실패했습니다. 파일이 손상되었을 수 있습니다.";
                            return result;
                        }
                    }
                    plainChunk = chunk - pad;
                }

                if (!sha1.Update(buffer.data(), plainChunk))
                {
                    result.error = L"암호화 모듈 오류가 발생했습니다.";
                    return result;
                }

                if (hOut != INVALID_HANDLE_VALUE && plainChunk > 0)
                {
                    DWORD written = 0;
                    if (!WriteFile(hOut, buffer.data(), static_cast<DWORD>(plainChunk), &written, nullptr) ||
                        written != plainChunk)
                    {
                        result.error = L"파일을 쓸 수 없습니다. 디스크 공간이나 권한을 확인해 주세요.";
                        return result;
                    }
                }

                processed += chunk;
                result.plainSize += plainChunk;
                remaining -= chunk;

                if (onProgress)
                {
                    auto now = std::chrono::steady_clock::now();
                    if (remaining == 0 ||
                        std::chrono::duration_cast<std::chrono::milliseconds>(now - lastReport).count() >= 100)
                    {
                        lastReport = now;
                        double elapsed = std::chrono::duration<double>(now - startTime).count();
                        ProgressInfo info;
                        info.currentFile = entryName;
                        info.processedBytes = processed;
                        info.totalBytes = header.cipherSize;
                        info.processedFiles = (remaining == 0) ? 1 : 0;
                        info.totalFiles = 1;
                        info.speedBytesPerSec = (elapsed > 0.0) ? processed / elapsed : 0.0;
                        info.remainingSeconds =
                            (info.speedBytesPerSec > 0.0)
                                ? static_cast<double>(remaining) / info.speedBytesPerSec
                                : 0.0;
                        onProgress(info);
                    }
                }
            }

            // Trailer: SHA-1(plaintext) encrypted with the original IV.
            uint8_t trailerPlain[kTrailerSize];
            std::memcpy(trailerPlain, header.trailer, kTrailerSize);
            uint8_t trailerIv[16];
            std::memcpy(trailerIv, header.iv, 16);
            if (!aes.Decrypt(trailerPlain, kTrailerSize, trailerIv) ||
                trailerPlain[kTrailerSize - 1] != 12)
            {
                result.error = L"파일 무결성 검사에 실패했습니다. 파일이 손상되었을 수 있습니다.";
                return result;
            }
            uint8_t digest[20] = {};
            if (!sha1.Finish(digest) || std::memcmp(digest, trailerPlain, 20) != 0)
            {
                result.error = L"파일 무결성 검사에 실패했습니다. 파일이 손상되었을 수 있습니다.";
                return result;
            }

            crc = Crc32Update(crc, header.trailer, kTrailerSize);
            uint32_t storedCrc = 0;
            if (!DecodeCheckField(header.checkField, storedCrc) || storedCrc != crc)
            {
                result.error = L"파일 무결성 검사에 실패했습니다. 파일이 손상되었을 수 있습니다.";
                return result;
            }

            result.ok = true;
            return result;
        }
    } // namespace

    bool EzcEngine::IsEzcArchive(const std::wstring& path)
    {
        std::wstring ext = PathHelper::GetExtension(path);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
        return ext == L".ezc";
    }

    std::wstring EzcEngine::GetEntryName(const std::wstring& archivePath)
    {
        std::wstring name = PathHelper::GetFileName(archivePath);
        if (name.length() > 4)
        {
            std::wstring ext = name.substr(name.length() - 4);
            std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
            if (ext == L".ezc")
                return name.substr(0, name.length() - 4);
        }
        return name.empty() ? L"decrypted" : name;
    }

    bool EzcEngine::ReadEntries(
        const std::wstring& archivePath,
        std::vector<ArchiveEntry>& outEntries,
        std::wstring& outErrorMessage,
        HWND hWndOwner,
        std::string* outPassword,
        const std::string& defaultPassphrase)
    {
        outEntries.clear();
        outErrorMessage.clear();

        HANDLE hFile = CreateFileW(archivePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE)
        {
            outErrorMessage = L"파일을 열 수 없습니다.";
            return false;
        }

        EzcHeader header;
        if (!ReadHeader(hFile, header, outErrorMessage))
        {
            CloseHandle(hFile);
            return false;
        }

        ArchiveEntry entry;
        entry.name = GetEntryName(archivePath);
        entry.fullPath = entry.name;
        entry.isDirectory = false;
        entry.isEncrypted = true;
        entry.compressedSize = header.cipherSize;
        // Exact plaintext size needs the padding length, which needs the
        // password; until then the ciphertext size is the closest estimate.
        entry.uncompressedSize = header.cipherSize;

        BY_HANDLE_FILE_INFORMATION info = {};
        if (GetFileInformationByHandle(hFile, &info))
            entry.lastModified = info.ftLastWriteTime;

        // Verify the password on open (like header-encrypted 7z) so the
        // verified password is reused at extraction time. Canceling the
        // prompt still lists the entry; extraction will prompt again.
        std::string password = defaultPassphrase;
        uint8_t key[32] = {};
        bool haveKey = false;
        if (!password.empty())
            haveKey = VerifyPassword(header, password, key);
        if (!haveKey && outPassword)
        {
            std::string resolved;
            if (ResolvePassword(header, archivePath, hWndOwner, "", resolved, key))
            {
                password = resolved;
                haveKey = true;
            }
        }
        if (haveKey)
        {
            if (outPassword) *outPassword = password;

            // Decrypt only the last block to learn the exact plaintext size.
            if (header.cipherSize > 0)
            {
                uint8_t lastBlock[16] = {};
                uint8_t chainIv[16] = {};
                LARGE_INTEGER lastPos = {};
                lastPos.QuadPart = static_cast<LONGLONG>(kHeaderSize + header.cipherSize - 16);
                bool readOk = SetFilePointerEx(hFile, lastPos, nullptr, FILE_BEGIN) &&
                              ReadExact(hFile, lastBlock, 16);
                if (readOk && header.cipherSize > 16)
                {
                    LARGE_INTEGER prevPos = {};
                    prevPos.QuadPart = static_cast<LONGLONG>(kHeaderSize + header.cipherSize - 32);
                    readOk = SetFilePointerEx(hFile, prevPos, nullptr, FILE_BEGIN) &&
                             ReadExact(hFile, chainIv, 16);
                }
                else if (readOk)
                {
                    std::memcpy(chainIv, header.iv, 16);
                }

                AesKey aes;
                if (readOk && aes.Init(key) && aes.Decrypt(lastBlock, 16, chainIv))
                {
                    uint8_t pad = lastBlock[15];
                    if (pad >= 1 && pad <= 16)
                        entry.uncompressedSize = header.cipherSize - pad;
                }
            }
            else
            {
                entry.uncompressedSize = 0;
            }
        }

        CloseHandle(hFile);
        outEntries.push_back(entry);
        return true;
    }

    bool EzcEngine::ExtractSelected(
        const std::wstring& archivePath,
        const std::wstring& destDir,
        const std::vector<std::wstring>& targetPaths,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        HWND hWndOwner,
        const std::string& defaultPassphrase,
        const std::wstring& stripPrefix)
    {
        std::wstring entryName = GetEntryName(archivePath);

        // Honor an explicit selection: nothing to do when the single entry
        // is not among the requested targets.
        if (!targetPaths.empty())
        {
            bool match = false;
            for (const auto& target : targetPaths)
            {
                std::wstring norm = PathHelper::Normalize(target);
                while (!norm.empty() && norm.back() == L'\\') norm.pop_back();
                if (norm == entryName || norm == PathHelper::Normalize(entryName))
                {
                    match = true;
                    break;
                }
            }
            if (!match)
                return true;
        }

        HANDLE hFile = CreateFileW(archivePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE)
        {
            if (outErrorMessage) *outErrorMessage = L"파일을 열 수 없습니다.";
            return false;
        }

        EzcHeader header;
        std::wstring error;
        if (!ReadHeader(hFile, header, error))
        {
            CloseHandle(hFile);
            if (outErrorMessage) *outErrorMessage = error;
            return false;
        }

        std::string password;
        uint8_t key[32] = {};
        if (!ResolvePassword(header, archivePath, hWndOwner, defaultPassphrase, password, key))
        {
            CloseHandle(hFile);
            if (outErrorMessage) *outErrorMessage = L"사용자가 암호 입력을 취소했습니다.";
            return false;
        }

        PathHelper::EnsureDirectoryExists(destDir);

        std::wstring outRelative = entryName;
        if (!stripPrefix.empty())
        {
            std::wstring normPrefix = PathHelper::Normalize(stripPrefix);
            while (!normPrefix.empty() && normPrefix.back() == L'\\') normPrefix.pop_back();
            if (outRelative.rfind(normPrefix + L"\\", 0) == 0)
                outRelative = outRelative.substr(normPrefix.length() + 1);
        }
        std::wstring destPath = PathHelper::Combine(destDir, outRelative);

        // Decrypt to a temporary file first so a corrupt .ezc (or a cancel)
        // never clobbers an existing file at the destination.
        std::wstring tempPath = destPath + L".ezctmp-" + std::to_wstring(GetCurrentProcessId());
        HANDLE hOut = CreateFileW(tempPath.c_str(), GENERIC_WRITE, 0, nullptr,
                                  CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hOut == INVALID_HANDLE_VALUE)
        {
            CloseHandle(hFile);
            if (outErrorMessage)
                *outErrorMessage = L"파일을 쓸 수 없습니다. 디스크 공간이나 권한을 확인해 주세요.";
            return false;
        }

        DecryptResult result = DecryptStream(hFile, header, key, hOut, entryName, onProgress, isCanceled);
        CloseHandle(hOut);
        CloseHandle(hFile);

        if (!result.ok)
        {
            DeleteFileW(tempPath.c_str());
            if (outErrorMessage) *outErrorMessage = result.error;
            return false;
        }

        if (!MoveFileExW(tempPath.c_str(), destPath.c_str(),
                         MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        {
            DeleteFileW(tempPath.c_str());
            if (outErrorMessage)
                *outErrorMessage = L"파일을 쓸 수 없습니다. 디스크 공간이나 권한을 확인해 주세요.";
            return false;
        }

        if (onProgress)
        {
            ProgressInfo info;
            info.currentFile = entryName;
            info.processedBytes = header.cipherSize;
            info.totalBytes = header.cipherSize;
            info.processedFiles = 1;
            info.totalFiles = 1;
            info.statusMessage = L"복호화 완료";
            onProgress(info);
        }
        return true;
    }

    bool EzcEngine::TestArchive(
        const std::wstring& archivePath,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        HWND hWndOwner,
        const std::string& defaultPassphrase)
    {
        HANDLE hFile = CreateFileW(archivePath.c_str(), GENERIC_READ, FILE_SHARE_READ,
                                   nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
        if (hFile == INVALID_HANDLE_VALUE)
        {
            if (outErrorMessage) *outErrorMessage = L"파일을 열 수 없습니다.";
            return false;
        }

        EzcHeader header;
        std::wstring error;
        if (!ReadHeader(hFile, header, error))
        {
            CloseHandle(hFile);
            if (outErrorMessage) *outErrorMessage = error;
            return false;
        }

        std::string password;
        uint8_t key[32] = {};
        if (!ResolvePassword(header, archivePath, hWndOwner, defaultPassphrase, password, key))
        {
            CloseHandle(hFile);
            if (outErrorMessage) *outErrorMessage = L"사용자가 암호 입력을 취소했습니다.";
            return false;
        }

        DecryptResult result = DecryptStream(hFile, header, key, INVALID_HANDLE_VALUE,
                                             GetEntryName(archivePath), onProgress, isCanceled);
        CloseHandle(hFile);

        if (!result.ok && outErrorMessage)
            *outErrorMessage = result.error;
        return result.ok;
    }
}
