#pragma once

#include <windows.h>
#include <string>

namespace EasyZip
{
    // Windows 10/11 UserChoice hash (the value that guards file associations).
    //
    // How it works (reverse-engineered; see Mozilla's WindowsUserChoice.cpp,
    // PS-SFTA and SetUserFTA): the default app for an extension is stored in
    //   HKCU\Software\Microsoft\Windows\CurrentVersion\Explorer\FileExts\<.ext>\UserChoice
    // as ProgId + Hash. The Hash is computed from five pieces of state:
    //   extension, current user SID, ProgId, the UserChoice key's last-write
    //   timestamp (truncated to the minute) and a static string built into
    //   Windows ("User Choice set via Windows User Experience {D18B6DD5-...}").
    // They are concatenated as a lowercase, null-terminated UTF-16 string,
    // MD5-hashed, then scrambled by two 32-bit mixing functions; the two
    // 8-byte outputs are XORed and Base64-encoded. Writing a ProgId without
    // the matching Hash makes Windows treat the association as tampered and
    // reset it, which is why plain registry writes do not work on Win10/11.
    //
    // This module is a clean-room port of the algorithm as published by
    // Mozilla (MPL 2.0, browser/components/shell/WindowsUserChoice.cpp),
    // which itself documents PS-SFTA, AssocHashGen and SetUserFTA as sources.
    class UserChoiceHash
    {
    public:
        // Compute the Hash string for the given extension/ProgId, using the
        // supplied timestamp (the UserChoice key's last-write time). The
        // timestamp is truncated to the minute inside, matching Windows.
        static std::wstring GenerateHash(
            const std::wstring& ext,
            const std::wstring& userSid,
            const std::wstring& progId,
            SYSTEMTIME timestamp);

        // Current user's SID as a string (e.g. "S-1-5-21-...-1001").
        static std::wstring GetCurrentUserSid();

        // Verify that the stored Hash for an extension matches the ProgId
        // currently in its UserChoice key. Returns false when the key, the
        // ProgId or the Hash is missing, or the hash does not match.
        static bool IsHashValid(const std::wstring& ext, const std::wstring& userSid);

        // Set the UserChoice for an extension to the given ProgId, computing
        // and writing the matching Hash. The existing UserChoice key is
        // deleted and recreated first (its ACL denies Set Value to the user).
        // Retries up to 5 times when a minute boundary is crossed while
        // writing. Returns true only when the written values verify.
        static bool SetUserChoice(const std::wstring& ext, const std::wstring& progId);

    private:
        static std::wstring FormatUserChoiceString(
            const std::wstring& ext,
            const std::wstring& userSid,
            const std::wstring& progId,
            SYSTEMTIME timestamp);

        static std::wstring HashString(const std::wstring& input);
    };
}
