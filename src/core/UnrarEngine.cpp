#include "UnrarEngine.h"
#include "PathHelper.h"
#include "PasswordDlg.h"
#include "third_party/unrar/unrar.h"
#include <chrono>
#include <unordered_set>
#include <algorithm>

namespace EasyZip
{
    typedef HANDLE(PASCAL* PFN_RAROpenArchiveEx)(struct RAROpenArchiveDataEx* ArchiveData);
    typedef int(PASCAL* PFN_RARCloseArchive)(HANDLE hArcData);
    typedef int(PASCAL* PFN_RARReadHeaderEx)(HANDLE hArcData, struct RARHeaderDataEx* HeaderData);
    typedef int(PASCAL* PFN_RARProcessFileW)(HANDLE hArcData, int Operation, wchar_t* DestPath, wchar_t* DestName);
    typedef void(PASCAL* PFN_RARSetCallback)(HANDLE hArcData, UNRARCALLBACK Callback, LPARAM UserData);
    typedef void(PASCAL* PFN_RARSetPassword)(HANDLE hArcData, char* Password);

    struct UnrarDll
    {
        HMODULE hModule = NULL;
        PFN_RAROpenArchiveEx RAROpenArchiveEx = nullptr;
        PFN_RARCloseArchive RARCloseArchive = nullptr;
        PFN_RARReadHeaderEx RARReadHeaderEx = nullptr;
        PFN_RARProcessFileW RARProcessFileW = nullptr;
        PFN_RARSetCallback RARSetCallback = nullptr;
        PFN_RARSetPassword RARSetPassword = nullptr;

        bool isLoaded = false;

        static UnrarDll& Instance()
        {
            static UnrarDll s_instance;
            return s_instance;
        }

        bool Load()
        {
            if (isLoaded) return true;

            std::wstring exeDir = PathHelper::GetExeDirectory();
            std::vector<std::wstring> candidates = {
                PathHelper::Combine(exeDir, L"UnRAR64.dll"),
                PathHelper::Combine(exeDir, L"unrar64.dll"),
                PathHelper::Combine(exeDir, L"tools\\UnRAR64.dll"),
                PathHelper::Combine(exeDir, L"..\\third_party\\unrar\\Binary\\x64\\UnRAR64.dll"),
                L"D:\\coding\\visualstudio\\easyzip\\third_party\\unrar\\Binary\\x64\\UnRAR64.dll"
            };

            for (const auto& path : candidates)
            {
                if (PathHelper::FileExists(path))
                {
                    hModule = LoadLibraryW(path.c_str());
                    if (hModule) break;
                }
            }

            if (!hModule)
            {
                hModule = LoadLibraryW(L"UnRAR64.dll");
            }

            if (!hModule) return false;

            RAROpenArchiveEx = reinterpret_cast<PFN_RAROpenArchiveEx>(GetProcAddress(hModule, "RAROpenArchiveEx"));
            RARCloseArchive = reinterpret_cast<PFN_RARCloseArchive>(GetProcAddress(hModule, "RARCloseArchive"));
            RARReadHeaderEx = reinterpret_cast<PFN_RARReadHeaderEx>(GetProcAddress(hModule, "RARReadHeaderEx"));
            RARProcessFileW = reinterpret_cast<PFN_RARProcessFileW>(GetProcAddress(hModule, "RARProcessFileW"));
            RARSetCallback = reinterpret_cast<PFN_RARSetCallback>(GetProcAddress(hModule, "RARSetCallback"));
            RARSetPassword = reinterpret_cast<PFN_RARSetPassword>(GetProcAddress(hModule, "RARSetPassword"));

            if (RAROpenArchiveEx && RARCloseArchive && RARReadHeaderEx && RARProcessFileW)
            {
                isLoaded = true;
                return true;
            }

            FreeLibrary(hModule);
            hModule = NULL;
            return false;
        }
    };

    struct UnrarContext
    {
        HWND hWndOwner = NULL;
        std::wstring archivePath;
        std::wstring passphraseW;
        bool canceled = false;
        uint64_t processedBytes = 0;
        uint64_t totalBytes = 0;
        uint32_t processedFiles = 0;
        uint32_t totalFiles = 0;
        std::wstring currentFile;
        ProgressCallback onProgress = nullptr;
        CancelCallback isCanceled = nullptr;
        std::chrono::steady_clock::time_point startTime;
    };

    static int CALLBACK UnrarCallbackProc(UINT msg, LPARAM UserData, LPARAM P1, LPARAM P2)
    {
        UnrarContext* ctx = reinterpret_cast<UnrarContext*>(UserData);
        if (!ctx) return -1;

        if (ctx->isCanceled && ctx->isCanceled())
        {
            ctx->canceled = true;
            return -1;
        }

        switch (msg)
        {
        case UCM_NEEDPASSWORDW:
        {
            wchar_t* pBuf = reinterpret_cast<wchar_t*>(P1);
            int maxChars = static_cast<int>(P2);
            if (!pBuf || maxChars <= 0) return -1;

            if (ctx->passphraseW.empty())
            {
                std::string passUtf8;
                HWND hParent = ctx->hWndOwner ? ctx->hWndOwner : GetActiveWindow();
                if (PasswordDlg::Prompt(hParent, ctx->archivePath, passUtf8))
                {
                    ctx->passphraseW = PathHelper::Utf8ToWide(passUtf8);
                }
                else
                {
                    ctx->canceled = true;
                    return -1;
                }
            }

            wcsncpy_s(pBuf, maxChars, ctx->passphraseW.c_str(), _TRUNCATE);
            return 1;
        }

        case UCM_NEEDPASSWORD:
        {
            char* pBuf = reinterpret_cast<char*>(P1);
            int maxChars = static_cast<int>(P2);
            if (!pBuf || maxChars <= 0) return -1;

            if (ctx->passphraseW.empty())
            {
                std::string passUtf8;
                HWND hParent = ctx->hWndOwner ? ctx->hWndOwner : GetActiveWindow();
                if (PasswordDlg::Prompt(hParent, ctx->archivePath, passUtf8))
                {
                    ctx->passphraseW = PathHelper::Utf8ToWide(passUtf8);
                }
                else
                {
                    ctx->canceled = true;
                    return -1;
                }
            }

            std::string passAnsi = PathHelper::WideToUtf8(ctx->passphraseW);
            strncpy_s(pBuf, maxChars, passAnsi.c_str(), _TRUNCATE);
            return 1;
        }

        case UCM_PROCESSDATA:
        {
            int chunkSize = static_cast<int>(P2);
            if (chunkSize > 0)
            {
                ctx->processedBytes += chunkSize;
                if (ctx->onProgress)
                {
                    auto now = std::chrono::steady_clock::now();
                    double elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - ctx->startTime).count() / 1000.0;
                    double speed = (elapsed > 0.05) ? (ctx->processedBytes / elapsed) : 0.0;
                    double remaining = (speed > 0.0 && ctx->totalBytes > ctx->processedBytes) ? ((ctx->totalBytes - ctx->processedBytes) / speed) : 0.0;

                    ProgressInfo info;
                    info.currentFile = ctx->currentFile;
                    info.processedBytes = ctx->processedBytes;
                    info.totalBytes = ctx->totalBytes > 0 ? ctx->totalBytes : ctx->processedBytes;
                    info.processedFiles = ctx->processedFiles;
                    info.totalFiles = ctx->totalFiles;
                    info.speedBytesPerSec = speed;
                    info.remainingSeconds = remaining;
                    info.statusMessage = L"추출하는 중: " + info.currentFile;
                    ctx->onProgress(info);
                }
            }
            return 1;
        }

        case UCM_CHANGEVOLUMEW:
        case UCM_CHANGEVOLUME:
            return 1;

        default:
            break;
        }

        return 1;
    }

    bool UnrarEngine::IsRarArchive(const std::wstring& path)
    {
        std::wstring ext = PathHelper::GetExtension(path);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
        if (ext == L".rar" || ext == L".r00" || ext == L".r01" || ext == L".rev")
        {
            return true;
        }

        // Check magic bytes: 'R' 'a' 'r' '!'
        HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (hFile == INVALID_HANDLE_VALUE) return false;

        unsigned char buf[8] = { 0 };
        DWORD bytesRead = 0;
        BOOL ok = ReadFile(hFile, buf, sizeof(buf), &bytesRead, NULL);
        CloseHandle(hFile);

        if (ok && bytesRead >= 4)
        {
            if (buf[0] == 0x52 && buf[1] == 0x61 && buf[2] == 0x72 && buf[3] == 0x21)
            {
                return true;
            }
        }

        return false;
    }

    bool UnrarEngine::ReadEntries(
        const std::wstring& archivePath,
        std::vector<ArchiveEntry>& outEntries,
        std::wstring& outErrorMessage,
        HWND hWndOwner)
    {
        outEntries.clear();
        outErrorMessage.clear();

        UnrarDll& dll = UnrarDll::Instance();
        if (!dll.Load())
        {
            outErrorMessage = L"UnRAR 모듈(UnRAR64.dll)을 로드할 수 없습니다.";
            return false;
        }

        UnrarContext ctx;
        ctx.hWndOwner = hWndOwner;
        ctx.archivePath = archivePath;

        RAROpenArchiveDataEx arcData = { 0 };
        arcData.ArcNameW = const_cast<wchar_t*>(archivePath.c_str());
        arcData.OpenMode = RAR_OM_LIST;
        arcData.Callback = UnrarCallbackProc;
        arcData.UserData = reinterpret_cast<LPARAM>(&ctx);

        HANDLE hArc = dll.RAROpenArchiveEx(&arcData);
        if (!hArc || arcData.OpenResult != 0)
        {
            if (ctx.canceled)
            {
                outErrorMessage = L"사용자가 암호 입력을 취소했습니다.";
            }
            else
            {
                outErrorMessage = L"RAR 아카이브를 열 수 없습니다 (코드: " + std::to_wstring(arcData.OpenResult) + L").";
            }
            return false;
        }

        RARHeaderDataEx header = { 0 };
        while (dll.RARReadHeaderEx(hArc, &header) == ERAR_SUCCESS)
        {
            ArchiveEntry entry;
            std::wstring norm = PathHelper::Normalize(header.FileNameW);
            entry.fullPath = norm;
            entry.name = PathHelper::GetFileName(norm);
            entry.isDirectory = (header.Flags & RHDF_DIRECTORY) != 0 || (norm.back() == L'\\');
            entry.isEncrypted = (header.Flags & RHDF_ENCRYPTED) != 0;
            entry.uncompressedSize = (static_cast<uint64_t>(header.UnpSizeHigh) << 32) | header.UnpSize;
            entry.compressedSize = (static_cast<uint64_t>(header.PackSizeHigh) << 32) | header.PackSize;

            if (header.FileCRC != 0)
            {
                wchar_t crcBuf[16];
                swprintf_s(crcBuf, L"%08X", header.FileCRC);
                entry.crc32Str = crcBuf;
            }

            outEntries.push_back(entry);

            int res = dll.RARProcessFileW(hArc, RAR_SKIP, NULL, NULL);
            if (res != ERAR_SUCCESS && res != ERAR_END_ARCHIVE)
            {
                break;
            }
        }

        dll.RARCloseArchive(hArc);

        if (ctx.canceled)
        {
            outErrorMessage = L"사용자가 작업을 취소했습니다.";
            return false;
        }

        return true;
    }

    bool UnrarEngine::ExtractAll(
        const std::wstring& archivePath,
        const std::wstring& destDir,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        HWND hWndOwner,
        const std::string& defaultPassphrase)
    {
        return ExtractSelected(
            archivePath,
            destDir,
            {},
            onProgress,
            isCanceled,
            outErrorMessage,
            hWndOwner,
            defaultPassphrase,
            L"");
    }

    bool UnrarEngine::ExtractSelected(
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
        UnrarDll& dll = UnrarDll::Instance();
        if (!dll.Load())
        {
            if (outErrorMessage) *outErrorMessage = L"UnRAR 모듈(UnRAR64.dll)을 로드할 수 없습니다.";
            return false;
        }

        // 1. First pass to calculate total bytes
        std::vector<ArchiveEntry> entries;
        std::wstring readErr;
        if (!ReadEntries(archivePath, entries, readErr, hWndOwner))
        {
            if (outErrorMessage) *outErrorMessage = readErr;
            return false;
        }

        bool hasFilter = !targetPaths.empty();
        std::unordered_set<std::wstring> targetSet;
        if (hasFilter)
        {
            for (const auto& tp : targetPaths)
            {
                std::wstring norm = PathHelper::Normalize(tp);
                while (!norm.empty() && norm.back() == L'\\') norm.pop_back();
                targetSet.insert(norm);
            }
        }

        uint64_t totalBytes = 0;
        uint32_t totalFiles = 0;
        for (const auto& e : entries)
        {
            if (hasFilter)
            {
                std::wstring norm = e.fullPath;
                while (!norm.empty() && norm.back() == L'\\') norm.pop_back();
                bool match = false;
                for (const auto& tgt : targetSet)
                {
                    if (norm == tgt || norm.rfind(tgt + L"\\", 0) == 0)
                    {
                        match = true;
                        break;
                    }
                }
                if (!match) continue;
            }

            if (!e.isDirectory)
            {
                totalBytes += e.uncompressedSize;
                totalFiles++;
            }
        }

        // 2. Perform actual extraction
        UnrarContext ctx;
        ctx.hWndOwner = hWndOwner;
        ctx.archivePath = archivePath;
        if (!defaultPassphrase.empty())
        {
            ctx.passphraseW = PathHelper::Utf8ToWide(defaultPassphrase);
        }
        ctx.totalBytes = totalBytes;
        ctx.totalFiles = totalFiles;
        ctx.onProgress = onProgress;
        ctx.isCanceled = isCanceled;
        ctx.startTime = std::chrono::steady_clock::now();

        RAROpenArchiveDataEx arcData = { 0 };
        arcData.ArcNameW = const_cast<wchar_t*>(archivePath.c_str());
        arcData.OpenMode = RAR_OM_EXTRACT;
        arcData.Callback = UnrarCallbackProc;
        arcData.UserData = reinterpret_cast<LPARAM>(&ctx);

        HANDLE hArc = dll.RAROpenArchiveEx(&arcData);
        if (!hArc || arcData.OpenResult != 0)
        {
            if (outErrorMessage)
            {
                *outErrorMessage = ctx.canceled ? L"사용자가 암호 입력을 취소했습니다." : L"RAR 아카이브를 열 수 없습니다.";
            }
            return false;
        }

        RARHeaderDataEx header = { 0 };
        bool success = true;

        while (dll.RARReadHeaderEx(hArc, &header) == ERAR_SUCCESS)
        {
            if (isCanceled && isCanceled())
            {
                ctx.canceled = true;
                break;
            }

            if (ctx.canceled) break;

            std::wstring norm = PathHelper::Normalize(header.FileNameW);
            std::wstring safeRelative = PathHelper::SanitizeRelativePath(norm);
            if (safeRelative.empty())
            {
                dll.RARProcessFileW(hArc, RAR_SKIP, NULL, NULL);
                continue;
            }

            bool isDir = (header.Flags & RHDF_DIRECTORY) != 0 || (norm.back() == L'\\');

            if (hasFilter)
            {
                std::wstring checkNorm = safeRelative;
                while (!checkNorm.empty() && checkNorm.back() == L'\\') checkNorm.pop_back();
                bool match = false;
                for (const auto& tgt : targetSet)
                {
                    if (checkNorm == tgt || checkNorm.rfind(tgt + L"\\", 0) == 0)
                    {
                        match = true;
                        break;
                    }
                }
                if (!match)
                {
                    dll.RARProcessFileW(hArc, RAR_SKIP, NULL, NULL);
                    continue;
                }
            }

            std::wstring outRelative = safeRelative;
            if (!stripPrefix.empty())
            {
                std::wstring normPrefix = PathHelper::Normalize(stripPrefix);
                while (!normPrefix.empty() && normPrefix.back() == L'\\') normPrefix.pop_back();

                if (outRelative == normPrefix)
                {
                    outRelative = PathHelper::GetFileName(normPrefix);
                }
                else if (outRelative.rfind(normPrefix + L"\\", 0) == 0)
                {
                    outRelative = outRelative.substr(normPrefix.length() + 1);
                }
            }

            std::wstring targetFullPath = PathHelper::Combine(destDir, outRelative);

            if (isDir)
            {
                PathHelper::EnsureDirectoryExists(targetFullPath);
                dll.RARProcessFileW(hArc, RAR_SKIP, NULL, NULL);
                continue;
            }

            PathHelper::EnsureDirectoryExists(PathHelper::GetDirectory(targetFullPath));
            ctx.currentFile = PathHelper::GetFileName(targetFullPath);

            int res = dll.RARProcessFileW(hArc, RAR_EXTRACT, NULL, const_cast<wchar_t*>(targetFullPath.c_str()));
            if (res != ERAR_SUCCESS)
            {
                if (res == ERAR_BAD_PASSWORD || res == ERAR_MISSING_PASSWORD)
                {
                    if (outErrorMessage) *outErrorMessage = L"암호가 일치하지 않거나 누락되었습니다.";
                }
                else
                {
                    if (outErrorMessage) *outErrorMessage = L"파일 추출 실패: " + ctx.currentFile;
                }
                success = false;
                break;
            }

            ctx.processedFiles++;
        }

        dll.RARCloseArchive(hArc);

        if (ctx.canceled)
        {
            if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
            return false;
        }

        return success;
    }

    bool UnrarEngine::TestArchive(
        const std::wstring& archivePath,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        HWND hWndOwner)
    {
        UnrarDll& dll = UnrarDll::Instance();
        if (!dll.Load())
        {
            if (outErrorMessage) *outErrorMessage = L"UnRAR 모듈(UnRAR64.dll)을 로드할 수 없습니다.";
            return false;
        }

        UnrarContext ctx;
        ctx.hWndOwner = hWndOwner;
        ctx.archivePath = archivePath;
        ctx.onProgress = onProgress;
        ctx.isCanceled = isCanceled;
        ctx.startTime = std::chrono::steady_clock::now();

        RAROpenArchiveDataEx arcData = { 0 };
        arcData.ArcNameW = const_cast<wchar_t*>(archivePath.c_str());
        arcData.OpenMode = RAR_OM_EXTRACT;
        arcData.Callback = UnrarCallbackProc;
        arcData.UserData = reinterpret_cast<LPARAM>(&ctx);

        HANDLE hArc = dll.RAROpenArchiveEx(&arcData);
        if (!hArc || arcData.OpenResult != 0)
        {
            if (outErrorMessage) *outErrorMessage = L"RAR 아카이브를 열 수 없습니다.";
            return false;
        }

        RARHeaderDataEx header = { 0 };
        bool success = true;

        while (dll.RARReadHeaderEx(hArc, &header) == ERAR_SUCCESS)
        {
            if (isCanceled && isCanceled())
            {
                ctx.canceled = true;
                break;
            }

            int res = dll.RARProcessFileW(hArc, RAR_TEST, NULL, NULL);
            if (res != ERAR_SUCCESS)
            {
                success = false;
                break;
            }
        }

        dll.RARCloseArchive(hArc);

        if (ctx.canceled)
        {
            if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
            return false;
        }

        return success;
    }
}
