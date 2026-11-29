#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include "ArchiveEngine.h"

namespace EasyZip
{
    class SevenZipEngine
    {
    public:
        // Returns true if the file is a 7z or numeric split archive (.7z, .001, etc.)
        static bool IsSevenZipArchive(const std::wstring& path);

        // Reads metadata of all entries in the 7z/split archive
        static bool ReadEntries(
            const std::wstring& archivePath,
            std::vector<ArchiveEntry>& outEntries,
            std::wstring& outErrorMessage,
            HWND hWndOwner = NULL,
            const std::string& defaultPassphrase = "",
            std::string* outPassword = nullptr);

        // Extracts all files to destDir
        static bool ExtractAll(
            const std::wstring& archivePath,
            const std::wstring& destDir,
            ProgressCallback onProgress = nullptr,
            CancelCallback isCanceled = nullptr,
            std::wstring* outErrorMessage = nullptr,
            HWND hWndOwner = NULL,
            const std::string& defaultPassphrase = "");

        // Extracts only specified files/folders to destDir
        static bool ExtractSelected(
            const std::wstring& archivePath,
            const std::wstring& destDir,
            const std::vector<std::wstring>& targetPaths,
            ProgressCallback onProgress = nullptr,
            CancelCallback isCanceled = nullptr,
            std::wstring* outErrorMessage = nullptr,
            HWND hWndOwner = NULL,
            const std::string& defaultPassphrase = "",
            const std::wstring& stripPrefix = L"");

        // Tests archive integrity
        static bool TestArchive(
            const std::wstring& archivePath,
            ProgressCallback onProgress = nullptr,
            CancelCallback isCanceled = nullptr,
            std::wstring* outErrorMessage = nullptr,
            HWND hWndOwner = NULL);
    };
}
