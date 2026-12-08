#include "UnrarEngine.h"
#include "PathHelper.h"
#include "PasswordDlg.h"
#include "third_party/unrar/unrar.h"
#include <chrono>
#include <unordered_set>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>
#include <cstring>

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

    // Shared state across all extraction worker threads. The UnRAR DLL invokes the
    // callback from whichever thread owns the archive handle, so every counter the
    // callback touches must be atomic and every UI/password/error action serialized.
    struct UnrarSharedState
    {
        HWND hWndOwner = NULL;
        std::wstring archivePath;
        std::atomic<uint64_t> processedBytes{ 0 };
        uint64_t totalBytes = 0;
        std::atomic<uint32_t> processedFiles{ 0 };
        uint32_t totalFiles = 0;
        std::atomic<bool> canceled{ false };
        ProgressCallback onProgress = nullptr;
        CancelCallback isCanceled = nullptr;
        std::chrono::steady_clock::time_point startTime;

        // True when the extraction runs on the calling (UI) thread: the callback
        // may report progress directly. False for parallel extraction: workers
        // only update the atomics, and the calling thread reports progress while
        // pumping messages (UI controls must only be touched on the UI thread,
        // otherwise SendDlgItemMessageW from a worker deadlocks against the
        // join()ing UI thread).
        bool reportFromCallback = true;
        // Last file any worker started (guarded by progressMutex); shown in the
        // status text when the UI thread reports progress.
        std::wstring lastFile;

        // Progress UI throttle (guarded by progressMutex): UCM_PROCESSDATA fires for
        // every decompressed block, so the UI is updated at most once per 100 ms or
        // 2 MB (same rule as the libarchive path).
        std::mutex progressMutex;
        std::chrono::steady_clock::time_point lastProgressTime;
        uint64_t nextProgressBytes = 0;

        // Password (guarded by passwordMutex): exactly one prompt even when several
        // workers hit an encrypted file at the same time.
        std::mutex passwordMutex;
        std::wstring passphraseW;

        // First error wins (guarded by errorMutex).
        std::mutex errorMutex;
        std::wstring firstError;
        bool hasError = false;

        void SetError(const std::wstring& msg)
        {
            std::lock_guard<std::mutex> lock(errorMutex);
            if (!hasError)
            {
                hasError = true;
                firstError = msg;
            }
        }

        void ReportProgress(const std::wstring& currentFile)
        {
            if (!onProgress) return;
            std::lock_guard<std::mutex> lock(progressMutex);
            auto now = std::chrono::steady_clock::now();
            auto msElapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastProgressTime).count();
            uint64_t pb = processedBytes.load();
            bool done = (totalBytes > 0 && pb >= totalBytes);
            if (msElapsed < 100 && pb < nextProgressBytes && !done) return;
            lastProgressTime = now;
            nextProgressBytes = pb + (2 * 1024 * 1024);

            double elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count() / 1000.0;
            double speed = (elapsed > 0.05) ? (pb / elapsed) : 0.0;
            double remaining = (speed > 0.0 && totalBytes > pb) ? ((totalBytes - pb) / speed) : 0.0;

            ProgressInfo info;
            info.currentFile = currentFile.empty() ? lastFile : currentFile;
            info.processedBytes = pb;
            info.totalBytes = totalBytes > 0 ? totalBytes : pb;
            info.processedFiles = processedFiles.load();
            info.totalFiles = totalFiles;
            info.speedBytesPerSec = speed;
            info.remainingSeconds = remaining;
            info.statusMessage = L"추출하는 중: " + info.currentFile;
            onProgress(info);
        }

        void ReportFinal()
        {
            if (!onProgress) return;
            std::lock_guard<std::mutex> lock(progressMutex);
            ProgressInfo info;
            info.processedBytes = processedBytes.load();
            info.totalBytes = totalBytes > 0 ? totalBytes : processedBytes.load();
            info.processedFiles = processedFiles.load();
            info.totalFiles = totalFiles;
            info.speedBytesPerSec = 0.0;
            info.remainingSeconds = 0.0;
            info.statusMessage = L"압축 풀기 완료";
            onProgress(info);
        }
    };

    // Per-archive-handle context (one per worker thread). The DLL calls the callback
    // with this pointer; all shared data lives in UnrarSharedState.
    struct UnrarContext
    {
        UnrarSharedState* shared = nullptr;
        std::wstring currentFile; // this worker's current file (status text only)
    };

    static int CALLBACK UnrarCallbackProc(UINT msg, LPARAM UserData, LPARAM P1, LPARAM P2)
    {
        UnrarContext* ctx = reinterpret_cast<UnrarContext*>(UserData);
        if (!ctx || !ctx->shared) return -1;
        UnrarSharedState* s = ctx->shared;

        if (s->isCanceled && s->isCanceled())
        {
            s->canceled.store(true);
            return -1;
        }
        if (s->canceled.load()) return -1;

        switch (msg)
        {
        case UCM_NEEDPASSWORDW:
        {
            wchar_t* pBuf = reinterpret_cast<wchar_t*>(P1);
            int maxChars = static_cast<int>(P2);
            if (!pBuf || maxChars <= 0) return -1;

            std::lock_guard<std::mutex> lock(s->passwordMutex);
            if (s->passphraseW.empty())
            {
                std::string passUtf8;
                HWND hParent = s->hWndOwner ? s->hWndOwner : GetActiveWindow();
                if (PasswordDlg::Prompt(hParent, s->archivePath, passUtf8))
                {
                    s->passphraseW = PathHelper::Utf8ToWide(passUtf8);
                }
                else
                {
                    s->canceled.store(true);
                    return -1;
                }
            }

            wcsncpy_s(pBuf, maxChars, s->passphraseW.c_str(), _TRUNCATE);
            return 1;
        }

        case UCM_NEEDPASSWORD:
        {
            char* pBuf = reinterpret_cast<char*>(P1);
            int maxChars = static_cast<int>(P2);
            if (!pBuf || maxChars <= 0) return -1;

            std::lock_guard<std::mutex> lock(s->passwordMutex);
            if (s->passphraseW.empty())
            {
                std::string passUtf8;
                HWND hParent = s->hWndOwner ? s->hWndOwner : GetActiveWindow();
                if (PasswordDlg::Prompt(hParent, s->archivePath, passUtf8))
                {
                    s->passphraseW = PathHelper::Utf8ToWide(passUtf8);
                }
                else
                {
                    s->canceled.store(true);
                    return -1;
                }
            }

            std::string passAnsi = PathHelper::WideToUtf8(s->passphraseW);
            strncpy_s(pBuf, maxChars, passAnsi.c_str(), _TRUNCATE);
            return 1;
        }

        case UCM_PROCESSDATA:
        {
            int chunkSize = static_cast<int>(P2);
            if (chunkSize > 0)
            {
                s->processedBytes.fetch_add(static_cast<uint64_t>(chunkSize));
                if (s->reportFromCallback)
                {
                    s->ReportProgress(ctx->currentFile);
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

        UnrarSharedState shared;
        shared.hWndOwner = hWndOwner;
        shared.archivePath = archivePath;
        shared.startTime = std::chrono::steady_clock::now();
        shared.lastProgressTime = shared.startTime;

        UnrarContext ctx;
        ctx.shared = &shared;

        RAROpenArchiveDataEx arcData = { 0 };
        arcData.ArcNameW = const_cast<wchar_t*>(archivePath.c_str());
        arcData.OpenMode = RAR_OM_LIST;
        arcData.Callback = UnrarCallbackProc;
        arcData.UserData = reinterpret_cast<LPARAM>(&ctx);

        HANDLE hArc = dll.RAROpenArchiveEx(&arcData);
        if (!hArc || arcData.OpenResult != 0)
        {
            if (shared.canceled.load())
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
            entry.isDirectory = (header.Flags & RHDF_DIRECTORY) != 0 || (!norm.empty() && norm.back() == L'\\');
            entry.isEncrypted = (header.Flags & RHDF_ENCRYPTED) != 0;
            entry.isSolid = (header.Flags & RHDF_SOLID) != 0;
            entry.isSplit = (header.Flags & (RHDF_SPLITBEFORE | RHDF_SPLITAFTER)) != 0;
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
            memset(&header, 0, sizeof(header));
        }

        dll.RARCloseArchive(hArc);

        if (shared.canceled.load())
        {
            outErrorMessage = L"사용자가 작업을 취소했습니다.";
            return false;
        }

        return true;
    }

    // One worker thread: extracts the extractable files whose index (in header order,
    // counting only non-directory files that match the filter) falls in [startIdx, endIdx).
    // Non-solid archives only: each file is an independent stream, so workers can run
    // on separate archive handles. Returns false on error/cancel (details in shared).
    static bool ExtractRangeWorker(
        UnrarDll& dll,
        UnrarSharedState& shared,
        const std::wstring& archivePath,
        const std::wstring& destDir,
        const std::unordered_set<std::wstring>& targetSet,
        bool hasFilter,
        const std::wstring& stripPrefix,
        uint32_t startIdx,
        uint32_t endIdx)
    {
        UnrarContext ctx;
        ctx.shared = &shared;

        RAROpenArchiveDataEx arcData = { 0 };
        arcData.ArcNameW = const_cast<wchar_t*>(archivePath.c_str());
        arcData.OpenMode = RAR_OM_EXTRACT;
        arcData.Callback = UnrarCallbackProc;
        arcData.UserData = reinterpret_cast<LPARAM>(&ctx);

        HANDLE hArc = dll.RAROpenArchiveEx(&arcData);
        if (!hArc || arcData.OpenResult != 0)
        {
            shared.SetError(shared.canceled.load() ? L"사용자가 암호 입력을 취소했습니다." : L"RAR 아카이브를 열 수 없습니다.");
            return false;
        }

        std::wstring normPrefix;
        if (!stripPrefix.empty())
        {
            normPrefix = PathHelper::Normalize(stripPrefix);
            while (!normPrefix.empty() && normPrefix.back() == L'\\') normPrefix.pop_back();
        }

        RARHeaderDataEx header = { 0 };
        uint32_t fileIndex = 0; // extractable non-dir files seen so far, header order
        bool ok = true;

        while (dll.RARReadHeaderEx(hArc, &header) == ERAR_SUCCESS)
        {
            if (shared.canceled.load() || (shared.isCanceled && shared.isCanceled()))
            {
                shared.canceled.store(true);
                break;
            }

            std::wstring norm = PathHelper::Normalize(header.FileNameW);
            std::wstring safeRelative = PathHelper::SanitizeRelativePath(norm);
            if (safeRelative.empty())
            {
                dll.RARProcessFileW(hArc, RAR_SKIP, NULL, NULL);
                memset(&header, 0, sizeof(header));
                continue;
            }

            bool isDir = (header.Flags & RHDF_DIRECTORY) != 0 || (!norm.empty() && norm.back() == L'\\');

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
                    memset(&header, 0, sizeof(header));
                    continue;
                }
            }

            std::wstring outRelative = safeRelative;
            if (!normPrefix.empty())
            {
                if (outRelative == normPrefix)
                {
                    outRelative = isDir ? std::wstring() : PathHelper::GetFileName(normPrefix);
                }
                else if (outRelative.rfind(normPrefix + L"\\", 0) == 0)
                {
                    outRelative = outRelative.substr(normPrefix.length() + 1);
                }
            }

            std::wstring targetFullPath = PathHelper::Combine(destDir, outRelative);

            if (isDir)
            {
                // Directory entry: create it (idempotent, so every worker may do it;
                // this also preserves empty directories).
                PathHelper::EnsureDirectoryExists(targetFullPath);
                dll.RARProcessFileW(hArc, RAR_SKIP, NULL, NULL);
                memset(&header, 0, sizeof(header));
                continue;
            }

            uint32_t myIndex = fileIndex++;
            if (myIndex < startIdx)
            {
                dll.RARProcessFileW(hArc, RAR_SKIP, NULL, NULL);
                memset(&header, 0, sizeof(header));
                continue;
            }
            if (myIndex >= endIdx)
            {
                // Past this worker's range; nothing more to do.
                dll.RARProcessFileW(hArc, RAR_SKIP, NULL, NULL);
                break;
            }

            PathHelper::EnsureDirectoryExists(PathHelper::GetDirectory(targetFullPath));
            ctx.currentFile = PathHelper::GetFileName(targetFullPath);
            {
                std::lock_guard<std::mutex> lock(shared.progressMutex);
                shared.lastFile = ctx.currentFile;
            }

            int res = dll.RARProcessFileW(hArc, RAR_EXTRACT, NULL, const_cast<wchar_t*>(targetFullPath.c_str()));
            if (res != ERAR_SUCCESS)
            {
                if (res == ERAR_BAD_PASSWORD || res == ERAR_MISSING_PASSWORD)
                {
                    shared.SetError(L"암호가 일치하지 않거나 누락되었습니다.");
                }
                else
                {
                    // Include the UnRAR error code (ERAR_EOPEN=15: next volume
                    // not found, ERAR_BAD_DATA=12: CRC error, ERAR_EREAD=18, etc.)
                    // so a failure can be diagnosed instead of guessed at.
                    shared.SetError(L"파일 추출 실패: " + ctx.currentFile +
                        L" (UnRAR 오류 코드: " + std::to_wstring(res) + L")");
                }
                ok = false;
                break;
            }

            shared.processedFiles.fetch_add(1);
            memset(&header, 0, sizeof(header));
        }

        dll.RARCloseArchive(hArc);
        return ok && !shared.canceled.load();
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

        // 1. First pass to calculate total bytes and detect solid archives.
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
        bool anySolid = false;
        bool anySplit = false;
        for (const auto& e : entries)
        {
            if (e.isSolid) anySolid = true;
            if (e.isSplit) anySplit = true;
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


        // 2. Decide worker count. Parallel extraction splits the file list across
        // one UnRAR handle per thread; it only helps non-solid archives (solid
        // archives share one compression stream, so workers would redundantly
        // decompress everything before their range). Small archives stay sequential.
        unsigned threadCount = 1;
        // Multi-volume (split) archives extract sequentially: a file that
        // spans volumes (e.g. audio.rpf across part05-part12) needs volume
        // switches, and parallel workers that each skip through the same
        // volumes to reach their range fail the switch (ERAR_EOPEN).
        // WinRAR/Bandizip also extract multi-volume archives sequentially.
        if (!anySolid && !anySplit && totalFiles >= 8)
        {
            unsigned hw = std::thread::hardware_concurrency();
            if (hw == 0) hw = 4;
            threadCount = std::min<unsigned>(hw, 16);
            threadCount = std::min<unsigned>(threadCount, totalFiles);
        }

        UnrarSharedState shared;
        shared.hWndOwner = hWndOwner;
        shared.archivePath = archivePath;
        if (!defaultPassphrase.empty())
        {
            shared.passphraseW = PathHelper::Utf8ToWide(defaultPassphrase);
        }
        shared.totalBytes = totalBytes;
        shared.totalFiles = totalFiles;
        shared.onProgress = onProgress;
        shared.isCanceled = isCanceled;
        shared.startTime = std::chrono::steady_clock::now();
        shared.lastProgressTime = shared.startTime;
        shared.nextProgressBytes = 0;

        bool success = true;
        if (threadCount <= 1)
        {
            shared.reportFromCallback = true;
            success = ExtractRangeWorker(dll, shared, archivePath, destDir, targetSet, hasFilter, stripPrefix, 0, totalFiles);
        }
        else
        {
            // Parallel: workers only update the atomic counters. The calling (UI)
            // thread waits while pumping window messages and reports progress
            // itself every 100 ms. This keeps the progress dialog responsive and
            // avoids worker threads SendMessage-ing UI controls owned by the
            // join()ing UI thread (which deadlocks).
            shared.reportFromCallback = false;
            uint32_t base = totalFiles / threadCount;
            uint32_t rem = totalFiles % threadCount;
            std::vector<std::thread> workers;
            std::vector<char> results(threadCount, 1);
            for (unsigned i = 0; i < threadCount; ++i)
            {
                uint32_t startIdx = i * base + std::min<uint32_t>(i, rem);
                uint32_t count = base + (i < rem ? 1 : 0);
                uint32_t endIdx = startIdx + count;
                if (count == 0) break;
                workers.emplace_back([&, i, startIdx, endIdx]() {
                    results[i] = ExtractRangeWorker(dll, shared, archivePath, destDir, targetSet, hasFilter, stripPrefix, startIdx, endIdx) ? 1 : 0;
                });
            }

            std::vector<HANDLE> handles;
            for (auto& t : workers) handles.push_back(t.native_handle());
            auto lastReport = std::chrono::steady_clock::now();
            while (true)
            {
                DWORD res = MsgWaitForMultipleObjects(
                    static_cast<DWORD>(handles.size()), handles.data(), TRUE, 50, QS_ALLINPUT);
                if (res == WAIT_OBJECT_0 ||
                    WaitForMultipleObjects(static_cast<DWORD>(handles.size()), handles.data(), TRUE, 0) == WAIT_OBJECT_0)
                {
                    break; // all workers finished
                }
                // Pump window messages so the dialog (Cancel button etc.) stays alive.
                MSG msg;
                while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
                {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                // Periodic progress report on the UI thread.
                auto now = std::chrono::steady_clock::now();
                if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastReport).count() >= 100)
                {
                    lastReport = now;
                    shared.ReportProgress(L"");
                }
                if (shared.canceled.load()) break;
            }
            for (auto& t : workers) if (t.joinable()) t.join();
            for (char r : results) if (!r) success = false;
        }

        if (success && onProgress)
        {
            shared.ReportFinal();
        }

        if (shared.canceled.load())
        {
            if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
            return false;
        }
        if (!success && shared.hasError)
        {
            if (outErrorMessage) *outErrorMessage = shared.firstError;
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

        UnrarSharedState shared;
        shared.hWndOwner = hWndOwner;
        shared.archivePath = archivePath;
        shared.onProgress = onProgress;
        shared.isCanceled = isCanceled;
        shared.startTime = std::chrono::steady_clock::now();
        shared.lastProgressTime = shared.startTime;

        UnrarContext ctx;
        ctx.shared = &shared;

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
            if (shared.canceled.load() || (isCanceled && isCanceled()))
            {
                shared.canceled.store(true);
                break;
            }

            ctx.currentFile = PathHelper::GetFileName(PathHelper::Normalize(header.FileNameW));
            int res = dll.RARProcessFileW(hArc, RAR_TEST, NULL, NULL);
            if (res != ERAR_SUCCESS)
            {
                success = false;
                break;
            }
            memset(&header, 0, sizeof(header));
        }

        dll.RARCloseArchive(hArc);

        if (shared.canceled.load())
        {
            if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
            return false;
        }

        return success;
    }
}
