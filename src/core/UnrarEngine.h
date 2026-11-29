#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include "ArchiveEngine.h"

namespace EasyZip
{
    class UnrarEngine
    {
    public:
        // Returns true if the file is a RAR archive (by extension or header signature)
        static bool IsRarArchive(const std::wstring& path);

        // Reads metadata of all entries in the RAR archive
        static bool ReadEntries(
            const std::wstring& archivePath,
            std::vector<ArchiveEntry>& outEntries,
            std::wstring& outErrorMessage,
            HWND hWndOwner = NULL);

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
