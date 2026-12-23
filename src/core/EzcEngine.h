#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include "ArchiveEngine.h"

namespace EasyZip
{
    // EasyCrypt (.ezc) decryption.
    //
    // Format (verified against EasyCrypt 2.4.4.8 output):
    //   [0..6]     "EZC" + version bytes (2,4,4,8)
    //   [7..40]    signature "EasyCrypt 2.4 By Copynull@nate.com"
    //   [41..66]   GUID hex filler, last 8 bytes overwritten with an
    //              obfuscated "%08X" CRC32 check value (see EzcEngine.cpp)
    //   [67..82]   IV (16 random bytes)
    //   [83..98]   salt (16 random bytes)
    //   [99..162]  SHA-512(password in CP_ACP || salt)
    //   [163..]    AES-256-CBC ciphertext, key = hash[0..31], PKCS#7 padding
    //              (empty plaintext produces no ciphertext block)
    //   [last 32]  AES-256-CBC(key, IV, SHA-1(plaintext) + PKCS#7 padding)
    class EzcEngine
    {
    public:
        // Returns true if the path has a .ezc extension
        static bool IsEzcArchive(const std::wstring& path);

        // Original file name with the .ezc suffix removed
        static std::wstring GetEntryName(const std::wstring& archivePath);

        // Reads the single entry contained in the .ezc file. Prompts for the
        // password once so a wrong password is caught on open and the verified
        // password can be reused for extraction; canceling still lists the entry.
        static bool ReadEntries(
            const std::wstring& archivePath,
            std::vector<ArchiveEntry>& outEntries,
            std::wstring& outErrorMessage,
            HWND hWndOwner = NULL,
            std::string* outPassword = nullptr,
            const std::string& defaultPassphrase = "");

        // Decrypts the contained file into destDir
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

        // Verifies password, CRC check value and the SHA-1 trailer
        static bool TestArchive(
            const std::wstring& archivePath,
            ProgressCallback onProgress = nullptr,
            CancelCallback isCanceled = nullptr,
            std::wstring* outErrorMessage = nullptr,
            HWND hWndOwner = NULL,
            const std::string& defaultPassphrase = "");
    };
}
