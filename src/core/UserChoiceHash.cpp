#include "UserChoiceHash.h"

#include <sddl.h>
#include <wincrypt.h>
#include <bcrypt.h>
#include <winternl.h> // NT_SUCCESS
#include <vector>
#include <cstring>

#pragma comment(lib, "bcrypt.lib")
#pragma comment(lib, "crypt32.lib")

namespace EasyZip
{
    namespace
    {
        // MD5 via CNG (BCrypt). Returns the 16-byte digest as 4 DWORDs.
        bool CngMd5(const unsigned char* bytes, ULONG bytesLen, DWORD outMd5[4])
        {
            BCRYPT_ALG_HANDLE hAlg = nullptr;
            if (!NT_SUCCESS(BCryptOpenAlgorithmProvider(&hAlg, BCRYPT_MD5_ALGORITHM, nullptr, 0)))
            {
                return false;
            }

            bool ok = false;
            BCRYPT_HASH_HANDLE hHash = nullptr;
            if (NT_SUCCESS(BCryptCreateHash(hAlg, &hHash, nullptr, 0, nullptr, 0, 0)))
            {
                if (NT_SUCCESS(BCryptHashData(hHash, const_cast<unsigned char*>(bytes), bytesLen, 0)))
                {
                    if (NT_SUCCESS(BCryptFinishHash(hHash, reinterpret_cast<unsigned char*>(outMd5), 16, 0)))
                    {
                        ok = true;
                    }
                }
                BCryptDestroyHash(hHash);
            }
            BCryptCloseAlgorithmProvider(hAlg, 0);
            return ok;
        }

        std::wstring Base64Encode(const unsigned char* bytes, DWORD bytesLen)
        {
            DWORD base64Len = 0;
            if (!CryptBinaryToStringW(bytes, bytesLen,
                                      CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF,
                                      nullptr, &base64Len))
            {
                return std::wstring();
            }

            std::vector<wchar_t> base64(base64Len);
            if (!CryptBinaryToStringW(bytes, bytesLen,
                                      CRYPT_STRING_BASE64 | CRYPT_STRING_NOCRLF,
                                      base64.data(), &base64Len))
            {
                return std::wstring();
            }

            return std::wstring(base64.data());
        }

        inline DWORD WordSwap(DWORD v) { return (v >> 16) | (v << 16); }

        // Read the last-write FILETIME of an open registry key.
        bool GetKeyLastWriteTime(HKEY hKey, FILETIME& outTime)
        {
            return RegQueryInfoKeyW(hKey, nullptr, nullptr, nullptr, nullptr, nullptr,
                                    nullptr, nullptr, nullptr, nullptr, nullptr,
                                    &outTime) == ERROR_SUCCESS;
        }

        // Read a REG_SZ value from an open key. Empty string on failure.
        std::wstring ReadStringValue(HKEY hKey, const wchar_t* valueName)
        {
            DWORD dataSize = 0;
            if (RegQueryValueExW(hKey, valueName, nullptr, nullptr, nullptr, &dataSize) != ERROR_SUCCESS)
            {
                return std::wstring();
            }

            std::vector<wchar_t> buf(dataSize / sizeof(wchar_t) + 2, 0);
            DWORD sizeBytes = static_cast<DWORD>(buf.size() * sizeof(wchar_t));
            if (RegQueryValueExW(hKey, valueName, nullptr, nullptr,
                                 reinterpret_cast<LPBYTE>(buf.data()), &sizeBytes) != ERROR_SUCCESS)
            {
                return std::wstring();
            }

            return std::wstring(buf.data());
        }
    }

    std::wstring UserChoiceHash::GetCurrentUserSid()
    {
        HANDLE hToken = nullptr;
        if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &hToken))
        {
            return std::wstring();
        }

        DWORD userSize = 0;
        GetTokenInformation(hToken, TokenUser, nullptr, 0, &userSize);
        if (GetLastError() != ERROR_INSUFFICIENT_BUFFER || userSize == 0)
        {
            CloseHandle(hToken);
            return std::wstring();
        }

        std::vector<unsigned char> userBytes(userSize);
        if (!GetTokenInformation(hToken, TokenUser, userBytes.data(), userSize, &userSize))
        {
            CloseHandle(hToken);
            return std::wstring();
        }
        CloseHandle(hToken);

        wchar_t* rawSid = nullptr;
        if (!ConvertSidToStringSidW(
                reinterpret_cast<PTOKEN_USER>(userBytes.data())->User.Sid, &rawSid))
        {
            return std::wstring();
        }

        std::wstring sid(rawSid);
        LocalFree(rawSid);
        return sid;
    }

    std::wstring UserChoiceHash::FormatUserChoiceString(
        const std::wstring& ext,
        const std::wstring& userSid,
        const std::wstring& progId,
        SYSTEMTIME timestamp)
    {
        // Truncate to the minute: Windows hashes the key's last-write time
        // with seconds and milliseconds zeroed.
        timestamp.wSecond = 0;
        timestamp.wMilliseconds = 0;

        FILETIME fileTime = { 0 };
        if (!SystemTimeToFileTime(&timestamp, &fileTime))
        {
            return std::wstring();
        }

        // Static string built into Windows as part of the hash algorithm.
        static const wchar_t userExperience[] =
            L"User Choice set via Windows User Experience "
            L"{D18B6DD5-6124-4341-9318-804003BAFA0B}";

        wchar_t buffer[1024];
        int len = _snwprintf_s(buffer, _countof(buffer), _TRUNCATE,
                               L"%s%s%s%08lx%08lx%s",
                               ext.c_str(), userSid.c_str(), progId.c_str(),
                               fileTime.dwHighDateTime,
                               fileTime.dwLowDateTime,
                               userExperience);
        if (len < 0)
        {
            return std::wstring();
        }

        std::wstring result(buffer, static_cast<size_t>(len));
        // The whole string is lowercased before hashing.
        CharLowerW(const_cast<wchar_t*>(result.c_str()));
        return result;
    }

    std::wstring UserChoiceHash::HashString(const std::wstring& input)
    {
        // Input bytes include the null terminator (UTF-16).
        const unsigned char* inputBytes =
            reinterpret_cast<const unsigned char*>(input.c_str());
        int inputByteCount = static_cast<int>((input.length() + 1) * sizeof(wchar_t));

        constexpr size_t DWORDS_PER_BLOCK = 2;
        constexpr size_t BLOCK_SIZE = sizeof(DWORD) * DWORDS_PER_BLOCK;
        // Incomplete blocks are ignored.
        int blockCount = inputByteCount / static_cast<int>(BLOCK_SIZE);
        if (blockCount == 0)
        {
            return std::wstring();
        }

        DWORD md5[4] = { 0 };
        if (!CngMd5(inputBytes, static_cast<ULONG>(inputByteCount), md5))
        {
            return std::wstring();
        }

        // Constant multipliers for the scramble, one set per DWORD in a block.
        const DWORD C0s[DWORDS_PER_BLOCK][5] = {
            { md5[0] | 1, 0xCF98B111uL, 0x87085B9FuL, 0x12CEB96DuL, 0x257E1D83uL },
            { md5[1] | 1, 0xA27416F5uL, 0xD38396FFuL, 0x7C932B89uL, 0xBFA49F69uL }
        };
        const DWORD C1s[DWORDS_PER_BLOCK][5] = {
            { md5[0] | 1, 0xEF0569FBuL, 0x689B6B9FuL, 0x79F8A395uL, 0xC3EFEA97uL },
            { md5[1] | 1, 0xC31713DBuL, 0xDDCD1F0FuL, 0x59C3AF2DuL, 0x35BD1EC9uL }
        };

        DWORD h0 = 0;
        DWORD h1 = 0;
        DWORD h0Acc = 0;
        DWORD h1Acc = 0;

        for (int i = 0; i < blockCount; ++i)
        {
            for (size_t j = 0; j < DWORDS_PER_BLOCK; ++j)
            {
                const DWORD* C0 = C0s[j];
                const DWORD* C1 = C1s[j];

                DWORD inputDword = 0;
                memcpy(&inputDword,
                       &inputBytes[(i * DWORDS_PER_BLOCK + j) * sizeof(DWORD)],
                       sizeof(DWORD));

                h0 += inputDword;
                // Scramble 0
                h0 *= C0[0];
                h0 = WordSwap(h0) * C0[1];
                h0 = WordSwap(h0) * C0[2];
                h0 = WordSwap(h0) * C0[3];
                h0 = WordSwap(h0) * C0[4];
                h0Acc += h0;

                h1 += inputDword;
                // Scramble 1
                h1 = WordSwap(h1) * C1[1] + h1 * C1[0];
                h1 = (h1 >> 16) * C1[2] + h1 * C1[3];
                h1 = WordSwap(h1) * C1[4] + h1;
                h1Acc += h1;
            }
        }

        DWORD hash[2] = { h0 ^ h1, h0Acc ^ h1Acc };
        return Base64Encode(reinterpret_cast<const unsigned char*>(hash), sizeof(hash));
    }

    std::wstring UserChoiceHash::GenerateHash(
        const std::wstring& ext,
        const std::wstring& userSid,
        const std::wstring& progId,
        SYSTEMTIME timestamp)
    {
        std::wstring input = FormatUserChoiceString(ext, userSid, progId, timestamp);
        if (input.empty())
        {
            return std::wstring();
        }
        return HashString(input);
    }

    bool UserChoiceHash::IsHashValid(const std::wstring& ext, const std::wstring& userSid)
    {
        std::wstring keyPath =
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\" + ext;
        HKEY hAssocKey = nullptr;
        if (RegOpenKeyExW(HKEY_CURRENT_USER, keyPath.c_str(), 0, KEY_READ, &hAssocKey) != ERROR_SUCCESS)
        {
            return false;
        }

        HKEY hUserChoice = nullptr;
        LONG res = RegOpenKeyExW(hAssocKey, L"UserChoice", 0, KEY_READ, &hUserChoice);
        RegCloseKey(hAssocKey);
        if (res != ERROR_SUCCESS)
        {
            return false;
        }

        FILETIME lastWrite = { 0 };
        bool ok = GetKeyLastWriteTime(hUserChoice, lastWrite);
        std::wstring progId = ReadStringValue(hUserChoice, L"ProgId");
        std::wstring storedHash = ReadStringValue(hUserChoice, L"Hash");
        RegCloseKey(hUserChoice);

        if (!ok || progId.empty() || storedHash.empty())
        {
            return false;
        }

        SYSTEMTIME st = { 0 };
        if (!FileTimeToSystemTime(&lastWrite, &st))
        {
            return false;
        }

        std::wstring computed = GenerateHash(ext, userSid, progId, st);
        if (computed.empty())
        {
            return false;
        }

        return CompareStringOrdinal(computed.c_str(), -1, storedHash.c_str(), -1, FALSE) == CSTR_EQUAL;
    }

    bool UserChoiceHash::SetUserChoice(const std::wstring& ext, const std::wstring& progId)
    {
        std::wstring userSid = GetCurrentUserSid();
        if (userSid.empty())
        {
            return false;
        }

        std::wstring assocPath =
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Explorer\\FileExts\\" + ext;
        std::wstring userChoicePath = assocPath + L"\\UserChoice";

        // The UserChoice key denies Set Value to the user, so delete and
        // recreate it (the Firefox/Chrome approach). Deleting a missing key
        // fails harmlessly.
        for (int attempt = 0; attempt < 5; ++attempt)
        {
            RegDeleteTreeW(HKEY_CURRENT_USER, userChoicePath.c_str());

            HKEY hUserChoice = nullptr;
            if (RegCreateKeyExW(HKEY_CURRENT_USER, userChoicePath.c_str(), 0, nullptr, 0,
                                KEY_WRITE | KEY_READ, nullptr, &hUserChoice, nullptr) != ERROR_SUCCESS)
            {
                return false;
            }

            // Write ProgId first; this stamps the key's last-write time.
            if (RegSetValueExW(hUserChoice, L"ProgId", 0, REG_SZ,
                               reinterpret_cast<const BYTE*>(progId.c_str()),
                               static_cast<DWORD>((progId.length() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS)
            {
                RegCloseKey(hUserChoice);
                return false;
            }

            FILETIME lastWrite = { 0 };
            if (!GetKeyLastWriteTime(hUserChoice, lastWrite))
            {
                RegCloseKey(hUserChoice);
                return false;
            }

            SYSTEMTIME st = { 0 };
            if (!FileTimeToSystemTime(&lastWrite, &st))
            {
                RegCloseKey(hUserChoice);
                return false;
            }

            std::wstring hash = GenerateHash(ext, userSid, progId, st);
            if (hash.empty())
            {
                RegCloseKey(hUserChoice);
                return false;
            }

            // Writing Hash also updates the last-write time, but the hash is
            // computed from the time truncated to the minute, so it stays
            // valid unless a minute boundary is crossed in between.
            if (RegSetValueExW(hUserChoice, L"Hash", 0, REG_SZ,
                               reinterpret_cast<const BYTE*>(hash.c_str()),
                               static_cast<DWORD>((hash.length() + 1) * sizeof(wchar_t))) != ERROR_SUCCESS)
            {
                RegCloseKey(hUserChoice);
                return false;
            }
            RegCloseKey(hUserChoice);

            // Verify against the (possibly updated) last-write time. If a
            // minute boundary was crossed, retry with the fresh timestamp.
            if (IsHashValid(ext, userSid))
            {
                return true;
            }
        }

        return false;
    }
}
