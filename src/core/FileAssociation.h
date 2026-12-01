#pragma once

#include <windows.h>
#include <string>
#include <vector>

namespace EasyZip
{
    class FileAssociation
    {
    public:
        static const std::vector<std::wstring>& GetSupportedExtensions();
        static bool IsExtensionRegistered(const std::wstring& ext);
        static bool RegisterExtension(const std::wstring& ext);
        static bool UnregisterExtension(const std::wstring& ext);

        // One-click default (Bandizip-style): register the ProgId AND write
        // the UserChoice entry (ProgId + matching Hash) so Windows 11 accepts
        // EasyZip as the default app for this extension immediately, without
        // the user having to pick it in Settings. Returns true only when the
        // written UserChoice verifies.
        static bool SetDefaultForExtension(const std::wstring& ext);
        // True when the extension's UserChoice currently points at EasyZip
        // AND its Hash verifies (i.e. Windows really treats EasyZip as default).
        static bool IsDefaultForExtension(const std::wstring& ext);
        static void RegisterAll();
        static void UnregisterAll();
        static void RegisterShellMenu();
        static void UnregisterShellMenu();
        static void RegisterNewFolderVerb(bool enable);
        static void BlockWindowsDefaultZipMenu(bool block);
        static void RegisterShellExtensionApproved(bool reg);
        static void RefreshShellIcons();

        // Windows 11 & Modern Windows Default Apps integration
        static void OpenWindowsDefaultAppsSettings();
        static void LaunchAdvancedAssociationUI();
    };
}
