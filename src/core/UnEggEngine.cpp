#include "UnEggEngine.h"
#include "PathHelper.h"
#include "PasswordDlg.h"
#include "third_party/unegg/include/unegg.h"
#include <chrono>
#include <unordered_set>
#include <algorithm>

namespace EasyZip
{
    struct UnEggDll
    {
        HMODULE hModule = NULL;
        EGGFunction_CreateEgg CreateEgg = nullptr;
        EGGFunction_DestroyEgg DestroyEgg = nullptr;
        EGGFunction_IsValidArchive IsValidArchive = nullptr;
        EGGFunction_OpenArchive OpenArchive = nullptr;
        EGGFunction_CloseArchive CloseArchive = nullptr;
        EGGFunction_Extract Extract = nullptr;
        EGGFunction_Test Test = nullptr;
        EGGFunction_GetFileCount GetFileCount = nullptr;
        EGGFunction_GetFileHeader GetFileHeader = nullptr;

        bool isLoaded = false;

        static UnEggDll& Instance()
        {
            static UnEggDll s_instance;
            return s_instance;
        }

        bool Load()
        {
            if (isLoaded) return true;

            std::wstring exeDir = PathHelper::GetExeDirectory();
            std::vector<std::wstring> candidates = {
                PathHelper::Combine(exeDir, L"UnEGG64.dll"),
                PathHelper::Combine(exeDir, L"unegg64.dll"),
                PathHelper::Combine(exeDir, L"tools\\UnEGG64.dll"),
                PathHelper::Combine(exeDir, L"..\\third_party\\unegg\\bin\\UnEGG64.dll"),
                L"D:\\coding\\visualstudio\\easyzip\\third_party\\unegg\\bin\\UnEGG64.dll"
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
                hModule = LoadLibraryW(L"UnEGG64.dll");
            }

            if (!hModule) return false;

            CreateEgg = reinterpret_cast<EGGFunction_CreateEgg>(GetProcAddress(hModule, "CreateEgg"));
            DestroyEgg = reinterpret_cast<EGGFunction_DestroyEgg>(GetProcAddress(hModule, "DestroyEgg"));
            IsValidArchive = reinterpret_cast<EGGFunction_IsValidArchive>(GetProcAddress(hModule, "IsValidArchive"));
            OpenArchive = reinterpret_cast<EGGFunction_OpenArchive>(GetProcAddress(hModule, "OpenArchive"));
            CloseArchive = reinterpret_cast<EGGFunction_CloseArchive>(GetProcAddress(hModule, "CloseArchive"));
            Extract = reinterpret_cast<EGGFunction_Extract>(GetProcAddress(hModule, "Extract"));
            Test = reinterpret_cast<EGGFunction_Test>(GetProcAddress(hModule, "Test"));
            GetFileCount = reinterpret_cast<EGGFunction_GetFileCount>(GetProcAddress(hModule, "GetFileCount"));
            GetFileHeader = reinterpret_cast<EGGFunction_GetFileHeader>(GetProcAddress(hModule, "GetFileHeader"));

            if (CreateEgg && DestroyEgg && OpenArchive && CloseArchive && Extract && GetFileCount && GetFileHeader)
            {
                isLoaded = true;
                return true;
            }

            FreeLibrary(hModule);
            hModule = NULL;
            return false;
        }
    };

    struct UnEggContext
    {
        HWND hWndOwner = NULL;
        std::wstring archivePath;
        std::wstring destDir;
        std::wstring passphraseW;
        bool hasFilter = false;
        std::unordered_set<std::wstring> targetSet;
        std::wstring stripPrefix;
        std::wstring currentFile;
        bool canceled = false;
        ProgressCallback onProgress = nullptr;
        CancelCallback isCanceled = nullptr;
    };

    static UINT __cdecl EggEventProc(void* user, UINT code, void* param)
    {
        UnEggContext* ctx = reinterpret_cast<UnEggContext*>(user);
        if (!ctx) return EGG_ERROR_FAIL;

        if (ctx->isCanceled && ctx->isCanceled())
        {
            ctx->canceled = true;
            return EGG_ERROR_CANCEL;
        }

        switch (code)
        {
        case eggevent::QueryPassword::CODE:
        {
            auto* qp = reinterpret_cast<eggevent::QueryPassword*>(param);
            if (!ctx->passphraseW.empty())
            {
                wcsncpy_s(qp->password, 1024, ctx->passphraseW.c_str(), _TRUNCATE);
                return EGG_ERROR_SUCCESS;
            }

            std::string passUtf8;
            HWND hParent = ctx->hWndOwner ? ctx->hWndOwner : GetActiveWindow();
            if (PasswordDlg::Prompt(hParent, ctx->archivePath, passUtf8))
            {
                ctx->passphraseW = PathHelper::Utf8ToWide(passUtf8);
                wcsncpy_s(qp->password, 1024, ctx->passphraseW.c_str(), _TRUNCATE);
                return EGG_ERROR_SUCCESS;
            }

            ctx->canceled = true;
            return EGG_ERROR_CANCEL;
        }

        case eggevent::Extract::CODE:
        {
            auto* ext = reinterpret_cast<eggevent::Extract*>(param);
            if (!ext || !ext->nameInArchive) return EGG_ERROR_FAIL;

            std::wstring rel = PathHelper::Normalize(ext->nameInArchive);
            std::wstring safeRel = PathHelper::SanitizeRelativePath(rel);

            if (ctx->hasFilter)
            {
                std::wstring checkNorm = safeRel;
                while (!checkNorm.empty() && checkNorm.back() == L'\\') checkNorm.pop_back();

                bool match = false;
                for (const auto& tgt : ctx->targetSet)
                {
                    if (checkNorm == tgt || checkNorm.rfind(tgt + L"\\", 0) == 0)
                    {
                        match = true;
                        break;
                    }
                }
                if (!match) return EGG_ERROR_SKIP;
            }

            std::wstring outRel = safeRel;
            if (!ctx->stripPrefix.empty())
            {
                std::wstring normPrefix = PathHelper::Normalize(ctx->stripPrefix);
                while (!normPrefix.empty() && normPrefix.back() == L'\\') normPrefix.pop_back();

                if (outRel == normPrefix)
                {
                    outRel = PathHelper::GetFileName(normPrefix);
                }
                else if (outRel.rfind(normPrefix + L"\\", 0) == 0)
                {
                    outRel = outRel.substr(normPrefix.length() + 1);
                }
            }

            if (outRel.empty()) return EGG_ERROR_SKIP;

            std::wstring fullTarget = PathHelper::Combine(ctx->destDir, outRel);
            PathHelper::EnsureDirectoryExists(PathHelper::GetDirectory(fullTarget));
            wcsncpy_s(ext->fileName, MAX_PATH, fullTarget.c_str(), _TRUNCATE);
            ctx->currentFile = PathHelper::GetFileName(fullTarget);
            return EGG_ERROR_SUCCESS;
        }

        case eggevent::Progress::CODE:
        {
            auto* prog = reinterpret_cast<eggevent::Progress*>(param);
            if (ctx->onProgress && prog->total > 0)
            {
                ProgressInfo info;
                info.processedBytes = prog->current;
                info.totalBytes = prog->total;
                info.currentFile = ctx->currentFile;
                info.statusMessage = L"추출하는 중: " + ctx->currentFile;
                ctx->onProgress(info);
            }
            return EGG_ERROR_SUCCESS;
        }

        default:
            break;
        }

        return EGG_ERROR_SUCCESS;
    }

    bool UnEggEngine::IsEggOrAlzArchive(const std::wstring& path)
    {
        std::wstring ext = PathHelper::GetExtension(path);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
        if (ext == L".egg" || ext == L".alz")
        {
            return true;
        }

        // Check magic bytes:
        // ALZ: 'A' 'L' 'Z' (0x41 0x4C 0x5A)
        // EGG: 'E' 'G' 'G' 'A' (0x45 0x47 0x47 0x41)
        HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (hFile == INVALID_HANDLE_VALUE) return false;

        unsigned char buf[4] = { 0 };
        DWORD bytesRead = 0;
        BOOL ok = ReadFile(hFile, buf, sizeof(buf), &bytesRead, NULL);
        CloseHandle(hFile);

        if (ok && bytesRead >= 3)
        {
            if (buf[0] == 0x41 && buf[1] == 0x4C && buf[2] == 0x5A) return true;
            if (bytesRead >= 4 && buf[0] == 0x45 && buf[1] == 0x47 && buf[2] == 0x47 && buf[3] == 0x41) return true;
        }

        return false;
    }

    bool UnEggEngine::ReadEntries(
        const std::wstring& archivePath,
        std::vector<ArchiveEntry>& outEntries,
        std::wstring& outErrorMessage,
        HWND hWndOwner)
    {
        outEntries.clear();
        outErrorMessage.clear();

        UnEggDll& dll = UnEggDll::Instance();
        if (!dll.Load())
        {
            outErrorMessage = L"ALZ/EGG 지원 모듈(UnEGG64.dll)을 로드할 수 없습니다.";
            return false;
        }

        UnEggContext ctx;
        ctx.hWndOwner = hWndOwner;
        ctx.archivePath = archivePath;

        egg_handle hEgg = 0;
        UINT res = dll.CreateEgg(&hEgg, EggEventProc, &ctx);
        if (res != EGG_ERROR_SUCCESS || hEgg == 0)
        {
            outErrorMessage = L"EGG 핸들을 생성할 수 없습니다.";
            return false;
        }

        res = dll.OpenArchive(hEgg, archivePath.c_str());
        if (res != EGG_ERROR_SUCCESS)
        {
            dll.DestroyEgg(&hEgg);
            if (ctx.canceled)
            {
                outErrorMessage = L"사용자가 암호 입력을 취소했습니다.";
            }
            else
            {
                outErrorMessage = L"ALZ/EGG 아카이브를 열 수 없습니다 (오류 코드: " + std::to_wstring(res) + L").";
            }
            return false;
        }

        size_t count = 0;
        dll.GetFileCount(hEgg, &count);

        for (size_t i = 0; i < count; ++i)
        {
            EGGFileHeader header = { 0 };
            header.size = sizeof(header);
            if (dll.GetFileHeader(hEgg, i, &header) == EGG_ERROR_SUCCESS && header.fileName)
            {
                ArchiveEntry entry;
                std::wstring norm = PathHelper::Normalize(header.fileName);
                entry.fullPath = norm;
                entry.name = PathHelper::GetFileName(norm);
                entry.uncompressedSize = header.unpackedSize;
                entry.compressedSize = header.packedSize;
                entry.isEncrypted = (header.encrypted != FALSE);
                entry.isDirectory = (header.attribute & FILE_ATTRIBUTE_DIRECTORY) != 0 || (norm.back() == L'\\');

                if (header.crc != 0)
                {
                    wchar_t crcBuf[16];
                    swprintf_s(crcBuf, L"%08X", header.crc);
                    entry.crc32Str = crcBuf;
                }

                outEntries.push_back(entry);
            }
        }

        dll.CloseArchive(hEgg);
        dll.DestroyEgg(&hEgg);

        return true;
    }

    bool UnEggEngine::ExtractAll(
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

    bool UnEggEngine::ExtractSelected(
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
        UnEggDll& dll = UnEggDll::Instance();
        if (!dll.Load())
        {
            if (outErrorMessage) *outErrorMessage = L"ALZ/EGG 지원 모듈(UnEGG64.dll)을 로드할 수 없습니다.";
            return false;
        }

        PathHelper::EnsureDirectoryExists(destDir);

        UnEggContext ctx;
        ctx.hWndOwner = hWndOwner;
        ctx.archivePath = archivePath;
        ctx.destDir = destDir;
        if (!defaultPassphrase.empty())
        {
            ctx.passphraseW = PathHelper::Utf8ToWide(defaultPassphrase);
        }
        ctx.hasFilter = !targetPaths.empty();
        for (const auto& tp : targetPaths)
        {
            std::wstring norm = PathHelper::Normalize(tp);
            while (!norm.empty() && norm.back() == L'\\') norm.pop_back();
            ctx.targetSet.insert(norm);
        }
        ctx.stripPrefix = stripPrefix;
        ctx.onProgress = onProgress;
        ctx.isCanceled = isCanceled;

        egg_handle hEgg = 0;
        UINT res = dll.CreateEgg(&hEgg, EggEventProc, &ctx);
        if (res != EGG_ERROR_SUCCESS || hEgg == 0)
        {
            if (outErrorMessage) *outErrorMessage = L"EGG 핸들을 생성할 수 없습니다.";
            return false;
        }

        res = dll.OpenArchive(hEgg, archivePath.c_str());
        if (res != EGG_ERROR_SUCCESS)
        {
            dll.DestroyEgg(&hEgg);
            if (outErrorMessage)
            {
                *outErrorMessage = ctx.canceled ? L"사용자가 암호 입력을 취소했습니다." : L"ALZ/EGG 아카이브를 열 수 없습니다.";
            }
            return false;
        }

        res = dll.Extract(hEgg);

        dll.CloseArchive(hEgg);
        dll.DestroyEgg(&hEgg);

        if (ctx.canceled)
        {
            if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
            return false;
        }

        if (res != EGG_ERROR_SUCCESS && res != EGG_ERROR_SKIP)
        {
            if (outErrorMessage)
            {
                *outErrorMessage = L"ALZ/EGG 추출 실패 (오류 코드: " + std::to_wstring(res) + L").";
            }
            return false;
        }

        return true;
    }

    bool UnEggEngine::TestArchive(
        const std::wstring& archivePath,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        HWND hWndOwner)
    {
        UnEggDll& dll = UnEggDll::Instance();
        if (!dll.Load())
        {
            if (outErrorMessage) *outErrorMessage = L"ALZ/EGG 지원 모듈(UnEGG64.dll)을 로드할 수 없습니다.";
            return false;
        }

        UnEggContext ctx;
        ctx.hWndOwner = hWndOwner;
        ctx.archivePath = archivePath;
        ctx.onProgress = onProgress;
        ctx.isCanceled = isCanceled;

        egg_handle hEgg = 0;
        UINT res = dll.CreateEgg(&hEgg, EggEventProc, &ctx);
        if (res != EGG_ERROR_SUCCESS || hEgg == 0)
        {
            if (outErrorMessage) *outErrorMessage = L"EGG 핸들을 생성할 수 없습니다.";
            return false;
        }

        res = dll.OpenArchive(hEgg, archivePath.c_str());
        if (res != EGG_ERROR_SUCCESS)
        {
            dll.DestroyEgg(&hEgg);
            if (outErrorMessage) *outErrorMessage = L"ALZ/EGG 아카이브를 열 수 없습니다.";
            return false;
        }

        res = dll.Test(hEgg);

        dll.CloseArchive(hEgg);
        dll.DestroyEgg(&hEgg);

        if (ctx.canceled)
        {
            if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
            return false;
        }

        return (res == EGG_ERROR_SUCCESS);
    }
}
