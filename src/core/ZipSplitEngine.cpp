#include "ZipSplitEngine.h"
#include "PathHelper.h"
#include <chrono>
#include <algorithm>
#include <vector>

namespace EasyZip
{
    // High-performance CRC32 implementation using standard IEEE 802.3 polynomial
    class Crc32Calculator
    {
    public:
        Crc32Calculator()
        {
            for (uint32_t i = 0; i < 256; i++)
            {
                uint32_t c = i;
                for (int j = 0; j < 8; j++)
                {
                    c = (c & 1) ? (0xEDB88320L ^ (c >> 1)) : (c >> 1);
                }
                m_table[i] = c;
            }
        }

        uint32_t Update(uint32_t crc, const void* data, size_t length) const
        {
            const uint8_t* p = static_cast<const uint8_t*>(data);
            uint32_t c = crc ^ 0xFFFFFFFFL;
            for (size_t i = 0; i < length; i++)
            {
                c = m_table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
            }
            return c ^ 0xFFFFFFFFL;
        }

    private:
        uint32_t m_table[256];
    };

    static const Crc32Calculator s_crc32;

    static void GetDosDateTime(const FILETIME& ft, WORD& outDosDate, WORD& outDosTime)
    {
        FILETIME localFt;
        FileTimeToLocalFileTime(&ft, &localFt);
        if (!FileTimeToDosDateTime(&localFt, &outDosDate, &outDosTime))
        {
            outDosDate = 0x5421; // 2022-01-01
            outDosTime = 0x0000;
        }
    }

    static void CollectFilesRecursive(const std::wstring& dirPath, const std::wstring& relBase, std::vector<std::pair<std::wstring, std::wstring>>& outList)
    {
        std::wstring searchPattern = PathHelper::Combine(dirPath, L"*");
        WIN32_FIND_DATAW ffd;
        HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &ffd);
        if (hFind == INVALID_HANDLE_VALUE) return;
        do {
            if (wcscmp(ffd.cFileName, L".") == 0 || wcscmp(ffd.cFileName, L"..") == 0) continue;
            std::wstring full = PathHelper::Combine(dirPath, ffd.cFileName);
            std::wstring rel = PathHelper::Combine(relBase, ffd.cFileName);
            outList.push_back({ full, rel });
            if (ffd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) {
                CollectFilesRecursive(full, rel, outList);
            }
        } while (FindNextFileW(hFind, &ffd));
        FindClose(hFind);
    }

    struct ZipEntryMeta
    {
        std::string utf8Name;
        uint64_t uncompressedSize = 0;
        uint64_t compressedSize = 0;
        uint32_t crc32 = 0;
        WORD dosDate = 0;
        WORD dosTime = 0;
        uint32_t startDisk = 0;
        uint64_t startOffset = 0;
        bool isDir = false;
    };

    class SpannedZipWriter
    {
    public:
        SpannedZipWriter(const std::wstring& destZipPath, uint64_t splitSizeBytes)
            : m_destZipPath(destZipPath), m_splitSizeBytes(splitSizeBytes), m_hCurrentFile(INVALID_HANDLE_VALUE),
              m_currentDiskIndex(0), m_currentDiskOffset(0)
        {
            m_parentDir = PathHelper::GetDirectory(destZipPath);
            m_baseName = PathHelper::GetFileNameWithoutExtension(destZipPath);
        }

        ~SpannedZipWriter()
        {
            CloseCurrentVolume();
        }

        std::wstring GetVolumePath(uint32_t diskIndex, bool isLastVolume)
        {
            if (isLastVolume)
            {
                return PathHelper::Combine(m_parentDir, m_baseName + L".zip");
            }
            // Standard PKZIP naming: .z01, .z02, ..., .z99, .z100...
            wchar_t extBuf[32];
            swprintf_s(extBuf, L".z%02u", diskIndex + 1);
            return PathHelper::Combine(m_parentDir, m_baseName + extBuf);
        }

        bool OpenFirstVolume()
        {
            m_currentDiskIndex = 0;
            m_currentDiskOffset = 0;
            std::wstring volPath = GetVolumePath(0, false);
            m_hCurrentFile = CreateFileW(
                volPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                NULL);

            if (m_hCurrentFile == INVALID_HANDLE_VALUE) return false;
            m_createdFiles.push_back(volPath);

            // Write PKZIP Multi-Volume Spanned Archive Marker (0x08074B50)
            uint32_t spanMarker = 0x08074B50;
            return WriteRaw(&spanMarker, 4);
        }

        bool SwitchToNextVolume(bool isFinalZip = false)
        {
            CloseCurrentVolume();
            m_currentDiskIndex++;
            m_currentDiskOffset = 0;

            std::wstring volPath = GetVolumePath(m_currentDiskIndex, isFinalZip);
            m_hCurrentFile = CreateFileW(
                volPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                NULL);

            if (m_hCurrentFile == INVALID_HANDLE_VALUE) return false;
            m_createdFiles.push_back(volPath);
            return true;
        }

        bool WriteBytes(const void* data, size_t length)
        {
            const uint8_t* ptr = static_cast<const uint8_t*>(data);
            size_t remaining = length;

            while (remaining > 0)
            {
                if (m_hCurrentFile == INVALID_HANDLE_VALUE) return false;

                // Check if current volume is full
                if (m_currentDiskOffset >= m_splitSizeBytes)
                {
                    if (!SwitchToNextVolume(false)) return false;
                }

                uint64_t spaceInVol = m_splitSizeBytes - m_currentDiskOffset;
                size_t toWrite = remaining;
                if (toWrite > spaceInVol)
                {
                    toWrite = static_cast<size_t>(spaceInVol);
                }

                DWORD written = 0;
                if (!WriteFile(m_hCurrentFile, ptr, static_cast<DWORD>(toWrite), &written, NULL) || written != toWrite)
                {
                    return false;
                }

                m_currentDiskOffset += written;
                ptr += written;
                remaining -= written;
            }
            return true;
        }

        bool WriteRaw(const void* data, size_t length)
        {
            DWORD written = 0;
            if (!WriteFile(m_hCurrentFile, data, static_cast<DWORD>(length), &written, NULL) || written != length)
            {
                return false;
            }
            m_currentDiskOffset += written;
            return true;
        }

        uint32_t GetCurrentDisk() const { return m_currentDiskIndex; }
        uint64_t GetCurrentOffset() const { return m_currentDiskOffset; }

        void CloseCurrentVolume()
        {
            if (m_hCurrentFile != INVALID_HANDLE_VALUE)
            {
                CloseHandle(m_hCurrentFile);
                m_hCurrentFile = INVALID_HANDLE_VALUE;
            }
        }

        void AbortAndCleanup()
        {
            CloseCurrentVolume();
            for (const auto& f : m_createdFiles)
            {
                DeleteFileW(f.c_str());
            }
            m_createdFiles.clear();
        }

        const std::vector<std::wstring>& GetCreatedFiles() const { return m_createdFiles; }

    private:
        std::wstring m_destZipPath;
        std::wstring m_parentDir;
        std::wstring m_baseName;
        uint64_t m_splitSizeBytes;
        HANDLE m_hCurrentFile;
        uint32_t m_currentDiskIndex;
        uint64_t m_currentDiskOffset;
        std::vector<std::wstring> m_createdFiles;
    };

    static void AppendUint16(std::vector<uint8_t>& buf, uint16_t val)
    {
        buf.push_back(static_cast<uint8_t>(val & 0xFF));
        buf.push_back(static_cast<uint8_t>((val >> 8) & 0xFF));
    }

    static void AppendUint32(std::vector<uint8_t>& buf, uint32_t val)
    {
        buf.push_back(static_cast<uint8_t>(val & 0xFF));
        buf.push_back(static_cast<uint8_t>((val >> 8) & 0xFF));
        buf.push_back(static_cast<uint8_t>((val >> 16) & 0xFF));
        buf.push_back(static_cast<uint8_t>((val >> 24) & 0xFF));
    }

    static void AppendUint64(std::vector<uint8_t>& buf, uint64_t val)
    {
        for (int i = 0; i < 8; i++)
        {
            buf.push_back(static_cast<uint8_t>((val >> (i * 8)) & 0xFF));
        }
    }

    bool ZipSplitEngine::CompressSpannedZip(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& destArchive,
        int level,
        uint64_t splitSizeBytes,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage)
    {
        if (splitSizeBytes == 0)
        {
            if (outErrorMessage) *outErrorMessage = L"분할 크기가 지정되지 않았습니다.";
            return false;
        }

        PathHelper::EnsureDirectoryExists(PathHelper::GetDirectory(destArchive));

        // 1. Collect all files and calculate total bytes
        std::vector<std::pair<std::wstring, std::wstring>> filesToPack;
        for (const auto& src : sourcePaths)
        {
            if (PathHelper::FileExists(src))
            {
                filesToPack.push_back({ src, PathHelper::GetFileName(src) });
            }
            else if (PathHelper::DirectoryExists(src))
            {
                CollectFilesRecursive(src, PathHelper::GetFileName(src), filesToPack);
            }
        }

        if (filesToPack.empty())
        {
            if (outErrorMessage) *outErrorMessage = L"압축할 파일이 선택되지 않았습니다.";
            return false;
        }

        uint64_t totalBytes = 0;
        for (const auto& item : filesToPack)
        {
            WIN32_FILE_ATTRIBUTE_DATA fad;
            if (GetFileAttributesExW(item.first.c_str(), GetFileExInfoStandard, &fad))
            {
                if (!(fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY))
                {
                    totalBytes += (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                }
            }
        }

        SpannedZipWriter writer(destArchive, splitSizeBytes);
        if (!writer.OpenFirstVolume())
        {
            if (outErrorMessage) *outErrorMessage = L"1번 분할 볼륨(.z01)을 생성할 수 없습니다.";
            return false;
        }

        std::vector<ZipEntryMeta> metaEntries;
        std::vector<char> buffer(4 * 1024 * 1024); // 4MB high-speed streaming chunk

        uint64_t processedBytes = 0;
        uint32_t processedFiles = 0;
        uint32_t totalFiles = static_cast<uint32_t>(filesToPack.size());
        auto startTime = std::chrono::steady_clock::now();

        // 2. Stream all files
        for (const auto& item : filesToPack)
        {
            if (isCanceled && isCanceled())
            {
                writer.AbortAndCleanup();
                if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
                return false;
            }

            WIN32_FILE_ATTRIBUTE_DATA fad;
            if (!GetFileAttributesExW(item.first.c_str(), GetFileExInfoStandard, &fad)) continue;

            bool isDir = (fad.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0;
            uint64_t fileSize = isDir ? 0 : ((static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow);

            WORD dosDate = 0, dosTime = 0;
            GetDosDateTime(fad.ftLastWriteTime, dosDate, dosTime);

            std::wstring normRel = item.second;
            std::replace(normRel.begin(), normRel.end(), L'\\', L'/');
            if (isDir && !normRel.empty() && normRel.back() != L'/') normRel.push_back(L'/');
            std::string utf8Name = PathHelper::WideToUtf8(normRel);

            // Remember location for Central Directory
            ZipEntryMeta meta;
            meta.utf8Name = utf8Name;
            meta.uncompressedSize = fileSize;
            meta.compressedSize = fileSize; // Store (Level 0)
            meta.dosDate = dosDate;
            meta.dosTime = dosTime;
            meta.isDir = isDir;
            meta.startDisk = writer.GetCurrentDisk();
            meta.startOffset = writer.GetCurrentOffset();

            // Calculate CRC32 of file data beforehand (or streaming)
            uint32_t fileCrc = 0;
            if (!isDir && fileSize > 0)
            {
                HANDLE hSrc = CreateFileW(
                    item.first.c_str(),
                    GENERIC_READ,
                    FILE_SHARE_READ,
                    NULL,
                    OPEN_EXISTING,
                    FILE_FLAG_SEQUENTIAL_SCAN,
                    NULL);

                if (hSrc != INVALID_HANDLE_VALUE)
                {
                    DWORD bytesRead = 0;
                    while (ReadFile(hSrc, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, NULL) && bytesRead > 0)
                    {
                        fileCrc = s_crc32.Update(fileCrc, buffer.data(), bytesRead);
                    }
                    CloseHandle(hSrc);
                }
            }
            meta.crc32 = fileCrc;

            // Build Local File Header with Zip64 Extra Field (Tag 0x0001, size 16)
            std::vector<uint8_t> locHdr;
            AppendUint32(locHdr, 0x04034B50); // Signature
            AppendUint16(locHdr, 45);         // Version needed: 4.5 (Zip64)
            AppendUint16(locHdr, 0x0800);     // Flags: UTF-8 filename
            AppendUint16(locHdr, 0);          // Method: 0 (Store)
            AppendUint16(locHdr, dosTime);
            AppendUint16(locHdr, dosDate);
            AppendUint32(locHdr, fileCrc);
            AppendUint32(locHdr, 0xFFFFFFFF); // Compressed size (Zip64 indicator)
            AppendUint32(locHdr, 0xFFFFFFFF); // Uncompressed size (Zip64 indicator)
            AppendUint16(locHdr, static_cast<uint16_t>(utf8Name.size()));
            AppendUint16(locHdr, 20);         // Extra field length (Header ID 2B + Size 2B + 8B + 8B = 20B)
            locHdr.insert(locHdr.end(), utf8Name.begin(), utf8Name.end());

            // Zip64 Extra Field
            AppendUint16(locHdr, 0x0001); // Tag: Zip64
            AppendUint16(locHdr, 16);     // Data size: 16 bytes
            AppendUint64(locHdr, fileSize); // Uncompressed
            AppendUint64(locHdr, fileSize); // Compressed

            // Write Local Header across volumes if needed
            if (!writer.WriteBytes(locHdr.data(), locHdr.size()))
            {
                writer.AbortAndCleanup();
                if (outErrorMessage) *outErrorMessage = L"볼륨 파일에 로컬 헤더를 기록하지 못했습니다.";
                return false;
            }

            // Write file payload in chunks
            if (!isDir && fileSize > 0)
            {
                HANDLE hSrc = CreateFileW(
                    item.first.c_str(),
                    GENERIC_READ,
                    FILE_SHARE_READ,
                    NULL,
                    OPEN_EXISTING,
                    FILE_FLAG_SEQUENTIAL_SCAN,
                    NULL);

                if (hSrc == INVALID_HANDLE_VALUE)
                {
                    writer.AbortAndCleanup();
                    if (outErrorMessage) *outErrorMessage = L"원본 파일 열기 실패: " + item.first;
                    return false;
                }

                DWORD bytesRead = 0;
                while (ReadFile(hSrc, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, NULL) && bytesRead > 0)
                {
                    if (isCanceled && isCanceled())
                    {
                        CloseHandle(hSrc);
                        writer.AbortAndCleanup();
                        if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
                        return false;
                    }

                    if (!writer.WriteBytes(buffer.data(), bytesRead))
                    {
                        CloseHandle(hSrc);
                        writer.AbortAndCleanup();
                        if (outErrorMessage) *outErrorMessage = L"분할 볼륨 데이터 쓰기 실패 (디스크 용량 부족 확인).";
                        return false;
                    }

                    processedBytes += bytesRead;

                    if (onProgress)
                    {
                        auto now = std::chrono::steady_clock::now();
                        double elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count() / 1000.0;
                        double speed = (elapsed > 0.05 && processedBytes > 0) ? (processedBytes / elapsed) : 0.0;
                        double remaining = (speed > 0.0 && totalBytes > processedBytes) ? ((totalBytes - processedBytes) / speed) : 0.0;

                        ProgressInfo info;
                        info.currentFile = PathHelper::GetFileName(item.second);
                        info.processedBytes = processedBytes;
                        info.totalBytes = totalBytes > 0 ? totalBytes : processedBytes;
                        info.processedFiles = processedFiles;
                        info.totalFiles = totalFiles > 0 ? totalFiles : 1;
                        info.speedBytesPerSec = speed;
                        info.remainingSeconds = remaining;
                        info.statusMessage = L"ZIP 분할 압축하는 중... (" +
                            PathHelper::FormatFileSize(processedBytes) + L" / " +
                            PathHelper::FormatFileSize(totalBytes) + L")";
                        onProgress(info);
                    }
                }
                CloseHandle(hSrc);
            }

            processedFiles++;
            metaEntries.push_back(meta);
        }

        // 3. Switch to the final volume: <baseName>.zip
        // According to PKZIP specification, the last volume has the .zip extension and contains the Central Directory.
        if (!writer.SwitchToNextVolume(true))
        {
            writer.AbortAndCleanup();
            if (outErrorMessage) *outErrorMessage = L"마지막 ZIP 볼륨(.zip)을 생성하지 못했습니다.";
            return false;
        }

        uint32_t finalDiskIndex = writer.GetCurrentDisk();
        uint64_t cdStartDisk = finalDiskIndex;
        uint64_t cdStartOffset = writer.GetCurrentOffset();

        // 4. Write Central Directory Headers
        std::vector<uint8_t> cdData;
        for (const auto& meta : metaEntries)
        {
            AppendUint32(cdData, 0x02014B50); // Signature
            AppendUint16(cdData, 45);         // Version made by: 4.5
            AppendUint16(cdData, 45);         // Version needed: 4.5
            AppendUint16(cdData, 0x0800);     // Flags: UTF-8
            AppendUint16(cdData, 0);          // Method: 0 (Store)
            AppendUint16(cdData, meta.dosTime);
            AppendUint16(cdData, meta.dosDate);
            AppendUint32(cdData, meta.crc32);
            AppendUint32(cdData, 0xFFFFFFFF); // Compressed size indicator
            AppendUint32(cdData, 0xFFFFFFFF); // Uncompressed size indicator
            AppendUint16(cdData, static_cast<uint16_t>(meta.utf8Name.size()));
            AppendUint16(cdData, 32);         // Extra field length (Zip64: Tag 2B + Size 2B + uncomp 8B + comp 8B + offset 8B + disk 4B = 32B)
            AppendUint16(cdData, 0);          // Comment length
            AppendUint16(cdData, 0xFFFF);     // Disk number start indicator
            AppendUint16(cdData, 0);          // Internal attributes
            AppendUint32(cdData, meta.isDir ? 0x10 : 0x20); // External attributes (dir/file)
            AppendUint32(cdData, 0xFFFFFFFF); // Relative offset indicator
            cdData.insert(cdData.end(), meta.utf8Name.begin(), meta.utf8Name.end());

            // Zip64 Extra Field in Central Directory
            AppendUint16(cdData, 0x0001); // Tag: Zip64
            AppendUint16(cdData, 28);     // Data size: 28 bytes
            AppendUint64(cdData, meta.uncompressedSize);
            AppendUint64(cdData, meta.compressedSize);
            AppendUint64(cdData, meta.startOffset);
            AppendUint32(cdData, meta.startDisk);
        }

        uint64_t cdSize = cdData.size();
        if (!writer.WriteRaw(cdData.data(), cdData.size()))
        {
            writer.AbortAndCleanup();
            if (outErrorMessage) *outErrorMessage = L"Central Directory 기록 실패.";
            return false;
        }

        // 5. Write Zip64 End of Central Directory Record (0x06064B50)
        uint64_t zip64EocdOffset = writer.GetCurrentOffset();
        std::vector<uint8_t> zip64Eocd;
        AppendUint32(zip64Eocd, 0x06064B50); // Signature
        AppendUint64(zip64Eocd, 44);         // Size of Zip64 EOCD remaining fields
        AppendUint16(zip64Eocd, 45);         // Version made by
        AppendUint16(zip64Eocd, 45);         // Version needed
        AppendUint32(zip64Eocd, finalDiskIndex); // Number of this disk
        AppendUint32(zip64Eocd, static_cast<uint32_t>(cdStartDisk)); // Number of disk with start of CD
        AppendUint64(zip64Eocd, metaEntries.size()); // Total entries on this disk
        AppendUint64(zip64Eocd, metaEntries.size()); // Total entries
        AppendUint64(zip64Eocd, cdSize);     // Size of CD
        AppendUint64(zip64Eocd, cdStartOffset); // Offset of start of CD

        // 6. Write Zip64 End of Central Directory Locator (0x07064B50)
        AppendUint32(zip64Eocd, 0x07064B50); // Signature
        AppendUint32(zip64Eocd, finalDiskIndex); // Disk with start of zip64 EOCD
        AppendUint64(zip64Eocd, zip64EocdOffset); // Relative offset of zip64 EOCD
        AppendUint32(zip64Eocd, finalDiskIndex + 1); // Total number of disks

        // 7. Write standard End of Central Directory Record (EOCD, 0x06054B50)
        AppendUint32(zip64Eocd, 0x06054B50); // Signature
        AppendUint16(zip64Eocd, 0xFFFF);     // Number of this disk
        AppendUint16(zip64Eocd, 0xFFFF);     // Disk where CD starts
        AppendUint16(zip64Eocd, 0xFFFF);     // Total entries on this disk
        AppendUint16(zip64Eocd, 0xFFFF);     // Total entries
        AppendUint32(zip64Eocd, 0xFFFFFFFF); // Size of CD
        AppendUint32(zip64Eocd, 0xFFFFFFFF); // Offset of CD
        AppendUint16(zip64Eocd, 0);          // Comment length

        if (!writer.WriteRaw(zip64Eocd.data(), zip64Eocd.size()))
        {
            writer.AbortAndCleanup();
            if (outErrorMessage) *outErrorMessage = L"EOCD 기록 실패.";
            return false;
        }

        writer.CloseCurrentVolume();
        return true;
    }
}
