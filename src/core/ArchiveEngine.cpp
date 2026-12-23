#include "ArchiveEngine.h"
#include "UnrarEngine.h"
#include "SevenZipEngine.h"
#include "UnEggEngine.h"
#include "EzcEngine.h"
#include "ZipSplitEngine.h"
#include "PathHelper.h"
#include "EncodingHelper.h"
#include "PasswordDlg.h"
#include <archive.h>
#include <archive_entry.h>
#include <chrono>
#include <unordered_set>
#include <algorithm>
#include <atomic>
#include <mutex>
#include <thread>

namespace EasyZip
{
    struct ArchivePasswordContext
    {
        HWND hWndOwner = NULL;
        std::wstring archivePath;
        std::string passphraseUtf8;
        int failedAttempts = 0;
        bool canceled = false;
    };

    static const char* ArchivePassphraseCallback(struct archive*, void* client_data)
    {
        ArchivePasswordContext* ctx = reinterpret_cast<ArchivePasswordContext*>(client_data);
        if (!ctx || ctx->canceled) return nullptr;

        // If we already had a passphrase and callback is called again, the previous one failed
        if (!ctx->passphraseUtf8.empty())
        {
            ctx->failedAttempts++;
            ctx->passphraseUtf8.clear();
        }

        HWND hParent = ctx->hWndOwner ? ctx->hWndOwner : GetActiveWindow();
        std::string inputPass;
        if (PasswordDlg::Prompt(hParent, ctx->archivePath, inputPass))
        {
            ctx->passphraseUtf8 = inputPass;
            return ctx->passphraseUtf8.c_str();
        }
        else
        {
            ctx->canceled = true;
            return nullptr;
        }
    }
    static FILETIME UnixTimeToFILETIME(time_t t)
    {
        LONGLONG ll = Int32x32To64(static_cast<DWORD>(t), 10000000) + 116444736000000000;
        FILETIME ft;
        ft.dwLowDateTime = static_cast<DWORD>(ll);
        ft.dwHighDateTime = static_cast<DWORD>(ll >> 32);
        return ft;
    }

    static std::wstring FormatFileTime(const FILETIME& ft)
    {
        if (ft.dwLowDateTime == 0 && ft.dwHighDateTime == 0) return L"";
        SYSTEMTIME st;
        if (!FileTimeToSystemTime(&ft, &st)) return L"";
        SYSTEMTIME local;
        if (!SystemTimeToTzSpecificLocalTime(NULL, &st, &local)) return L"";

        wchar_t buf[64];
        swprintf_s(buf, L"%04d-%02d-%02d %02d:%02d:%02d",
            local.wYear, local.wMonth, local.wDay,
            local.wHour, local.wMinute, local.wSecond);
        return buf;
    }

    static std::string ResolveCodepage(const std::string& codepage)
    {
        if (!codepage.empty()) return codepage;
        return EncodingHelper::GetDefaultCodepageName();
    }

    static void ConfigureReaderCharset(struct archive* a, const std::string& codepage)
    {
        std::string cp = ResolveCodepage(codepage);
        // Apply hdrcharset globally
        std::string opt = "hdrcharset=" + cp;
        archive_read_set_options(a, opt.c_str());
        // Specifically apply to modules known for legacy encodings
        archive_read_set_format_option(a, "zip", "hdrcharset", cp.c_str());
        archive_read_set_format_option(a, "tar", "hdrcharset", cp.c_str());
        archive_read_set_format_option(a, "cpio", "hdrcharset", cp.c_str());
    }

    static std::wstring GetEntryPath(struct archive_entry* entry, UINT codepageId = 949)
    {
        const wchar_t* wpath = archive_entry_pathname_w(entry);
        if (wpath && wcslen(wpath) > 0)
        {
            return PathHelper::Normalize(wpath);
        }

        const char* u8path = archive_entry_pathname_utf8(entry);
        if (u8path && strlen(u8path) > 0)
        {
            return PathHelper::Normalize(PathHelper::Utf8ToWide(u8path));
        }

        const char* mpath = archive_entry_pathname(entry);
        if (mpath && strlen(mpath) > 0)
        {
            return PathHelper::Normalize(EncodingHelper::DecodeSmart(mpath, strlen(mpath), codepageId));
        }

        return L"";
    }

    bool ArchiveEngine::IsSupportedArchive(const std::wstring& path)
    {
        std::wstring ext = PathHelper::GetExtension(path);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);

        static const std::unordered_set<std::wstring> s_exts = {
            L".zip", L".7z", L".rar", L".tar", L".gz", L".tgz",
            L".bz2", L".tbz2", L".xz", L".txz", L".iso", L".cab",
            L".alz", L".egg", L".001", L".ezc"
        };
        if (s_exts.find(ext) != s_exts.end()) return true;

        if (ext.length() == 4 && (ext[1] == L'r' || ext[1] == L'z') &&
            iswdigit(ext[2]) && iswdigit(ext[3]))
        {
            return true;
        }

        return false;
    }

    int ArchiveEngine::OpenArchiveRead(struct archive* a, const std::wstring& archivePath, size_t bufferSize)
    {
        std::vector<std::wstring> volumes = PathHelper::GetVolumeFiles(archivePath);
        if (volumes.size() <= 1)
        {
            return archive_read_open_filename_w(a, archivePath.c_str(), bufferSize);
        }

        std::vector<const wchar_t*> volPtrs;
        volPtrs.reserve(volumes.size() + 1);
        for (const auto& v : volumes)
        {
            volPtrs.push_back(v.c_str());
        }
        volPtrs.push_back(nullptr);

        return archive_read_open_filenames_w(a, volPtrs.data(), bufferSize);
    }

    bool ArchiveEngine::IsSingleFolderArchive(
        const std::wstring& archivePath,
        std::wstring& outFolderName,
        std::string* outPassword,
        const std::string& defaultPassphrase)
    {
        outFolderName.clear();

        // 웹에서 다운로드된 압축 파일의 인터넷 출처 차단 태그(Zone.Identifier) 자동 해제
        PathHelper::UnblockFile(archivePath);

        if (EzcEngine::IsEzcArchive(archivePath))
        {
            return false;
        }

        if (UnrarEngine::IsRarArchive(archivePath) || 
            UnEggEngine::IsEggOrAlzArchive(archivePath) ||
            SevenZipEngine::IsSevenZipArchive(archivePath))
        {
            std::vector<ArchiveEntry> entries;
            std::wstring err;
            bool ok = false;
            if (UnrarEngine::IsRarArchive(archivePath))
                ok = UnrarEngine::ReadEntries(archivePath, entries, err);
            else if (UnEggEngine::IsEggOrAlzArchive(archivePath))
                ok = UnEggEngine::ReadEntries(archivePath, entries, err);
            else
                ok = SevenZipEngine::ReadEntries(archivePath, entries, err, NULL, defaultPassphrase, outPassword);

            if (!ok) return false;

            std::unordered_set<std::wstring> topLevelRoots;
            bool hasRootFiles = false;
            for (const auto& e : entries)
            {
                std::wstring norm = e.fullPath;
                while (!norm.empty() && norm.back() == L'\\') norm.pop_back();
                if (norm.empty()) continue;
                size_t slash = norm.find(L'\\');
                if (slash == std::wstring::npos)
                {
                    if (e.isDirectory) topLevelRoots.insert(norm);
                    else hasRootFiles = true;
                }
                else
                {
                    topLevelRoots.insert(norm.substr(0, slash));
                }
                if (hasRootFiles || topLevelRoots.size() > 1) return false;
            }
            if (!hasRootFiles && topLevelRoots.size() == 1)
            {
                outFolderName = *topLevelRoots.begin();
                return true;
            }
            return false;
        }

        struct archive* a = archive_read_new();
        if (!a) return false;

        archive_read_support_filter_all(a);
        archive_read_support_format_all(a);

        ConfigureReaderCharset(a, "");

        int r = OpenArchiveRead(a, archivePath, 1024 * 512);
        if (r != ARCHIVE_OK)
        {
            archive_read_free(a);
            return false;
        }

        std::unordered_set<std::wstring> topLevelRoots;
        bool hasRootFiles = false;
        int entryCount = 0;

        struct archive_entry* entry = nullptr;
        while (archive_read_next_header(a, &entry) == ARCHIVE_OK)
        {
            std::wstring rawPath = GetEntryPath(entry, CP_ACP);
            if (rawPath.empty()) continue;

            entryCount++;

            std::replace(rawPath.begin(), rawPath.end(), L'\\', L'/');

            size_t start = rawPath.find_first_not_of(L'/');
            if (start == std::wstring::npos) continue;
            std::wstring normPath = rawPath.substr(start);

            while (!normPath.empty() && normPath.back() == L'/')
            {
                normPath.pop_back();
            }
            if (normPath.empty()) continue;

            size_t slashPos = normPath.find(L'/');
            if (slashPos == std::wstring::npos)
            {
                bool isDir = (archive_entry_filetype(entry) == AE_IFDIR);
                if (!isDir && (rawPath.back() == L'/' || rawPath.back() == L'\\'))
                {
                    isDir = true;
                }

                if (isDir)
                {
                    topLevelRoots.insert(normPath);
                }
                else
                {
                    hasRootFiles = true;
                }
            }
            else
            {
                std::wstring rootName = normPath.substr(0, slashPos);
                topLevelRoots.insert(rootName);
            }

            if (hasRootFiles || topLevelRoots.size() > 1)
            {
                break;
            }
        }

        archive_read_free(a);

        if (entryCount > 0 && !hasRootFiles && topLevelRoots.size() == 1)
        {
            outFolderName = *topLevelRoots.begin();
            return true;
        }

        return false;
    }

    bool ArchiveEngine::ReadEntries(
        const std::wstring& archivePath,
        std::vector<ArchiveEntry>& outEntries,
        std::wstring& outErrorMessage,
        const std::string& codepage,
        HWND hWndOwner,
        std::string* outPassword,
        const std::string& defaultPassphrase)
    {
        outEntries.clear();
        outErrorMessage.clear();

        // 웹에서 다운로드된 압축 파일의 인터넷 출처 차단 태그(Zone.Identifier) 자동 해제
        PathHelper::UnblockFile(archivePath);
        for (const auto& vol : PathHelper::GetVolumeFiles(archivePath))
        {
            PathHelper::UnblockFile(vol);
        }

        if (EzcEngine::IsEzcArchive(archivePath))
        {
            return EzcEngine::ReadEntries(archivePath, outEntries, outErrorMessage, hWndOwner, outPassword, defaultPassphrase);
        }

        if (SevenZipEngine::IsSevenZipArchive(archivePath))
        {
            return SevenZipEngine::ReadEntries(archivePath, outEntries, outErrorMessage, hWndOwner, defaultPassphrase, outPassword);
        }

        if (UnrarEngine::IsRarArchive(archivePath))
        {
            return UnrarEngine::ReadEntries(archivePath, outEntries, outErrorMessage, hWndOwner);
        }

        if (UnEggEngine::IsEggOrAlzArchive(archivePath))
        {
            return UnEggEngine::ReadEntries(archivePath, outEntries, outErrorMessage, hWndOwner);
        }

        struct archive* a = archive_read_new();
        archive_read_support_filter_all(a);
        archive_read_support_format_all(a);

        ArchivePasswordContext pwdCtx;
        pwdCtx.hWndOwner = hWndOwner;
        pwdCtx.archivePath = archivePath;
        archive_read_set_passphrase_callback(a, &pwdCtx, ArchivePassphraseCallback);

        ConfigureReaderCharset(a, codepage);

        int r = OpenArchiveRead(a, archivePath, 1024 * 512);
        if (r != ARCHIVE_OK)
        {
            archive_read_free(a);
            if (SevenZipEngine::IsSevenZipArchive(archivePath))
            {
                return SevenZipEngine::ReadEntries(archivePath, outEntries, outErrorMessage, hWndOwner);
            }

            const char* err = archive_error_string(a);
            outErrorMessage = err ? PathHelper::Utf8ToWide(err) : L"아카이브를 열 수 없습니다.";
            return false;
        }

        UINT cpId = EncodingHelper::NameToCodepage(ResolveCodepage(codepage));
        struct archive_entry* entry = nullptr;
        bool readHeaderOk = false;
        while ((r = archive_read_next_header(a, &entry)) == ARCHIVE_OK)
        {
            readHeaderOk = true;
            std::wstring rawPath = GetEntryPath(entry, cpId);
            if (rawPath.empty()) continue;

            bool isDir = (archive_entry_filetype(entry) == AE_IFDIR);
            if (!isDir && (rawPath.back() == L'\\' || rawPath.back() == L'/'))
            {
                isDir = true;
            }

            std::wstring cleanPath = rawPath;
            while (!cleanPath.empty() && (cleanPath.back() == L'\\' || cleanPath.back() == L'/'))
            {
                cleanPath.pop_back();
            }

            std::wstring name = PathHelper::GetFileName(cleanPath);
            if (name.empty()) name = cleanPath;

            ArchiveEntry item;
            item.name = name;
            item.fullPath = cleanPath;
            item.isDirectory = isDir;
            item.isEncrypted = (archive_entry_is_encrypted(entry) != 0);
            item.uncompressedSize = isDir ? 0 : archive_entry_size(entry);
            item.compressedSize = 0;

            time_t mtime = archive_entry_mtime(entry);
            if (mtime > 0)
            {
                item.lastModified = UnixTimeToFILETIME(mtime);
                item.lastModifiedStr = FormatFileTime(item.lastModified);
            }

            outEntries.push_back(item);
        }

        archive_read_free(a);

        // If no entries read and there was an error, try SevenZipEngine
        if (!readHeaderOk && r != ARCHIVE_EOF && SevenZipEngine::IsSevenZipArchive(archivePath))
        {
            return SevenZipEngine::ReadEntries(archivePath, outEntries, outErrorMessage, hWndOwner);
        }

        return true;
    }

    static std::wstring ApplyStripPrefix(const std::wstring& safeRelative, const std::wstring& normPrefix, bool isDir)
    {
        if (normPrefix.empty()) return safeRelative;
        if (safeRelative == normPrefix)
        {
            return isDir ? std::wstring() : PathHelper::GetFileName(normPrefix);
        }
        if (safeRelative.rfind(normPrefix + L"\\", 0) == 0)
        {
            return safeRelative.substr(normPrefix.length() + 1);
        }
        return safeRelative;
    }

    bool ArchiveEngine::ExtractAll(
        const std::wstring& archivePath,
        const std::wstring& destDir,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        const std::string& codepage,
        HWND hWndOwner,
        const std::string& defaultPassphrase,
        const std::wstring& stripPrefix)
    {
        std::vector<std::wstring> emptyTargets;
        return ExtractSelected(archivePath, destDir, emptyTargets, onProgress, isCanceled, outErrorMessage, codepage, hWndOwner, defaultPassphrase, stripPrefix);
    }

    // Worker passphrase callback: returns the up-front resolved passphrase and
    // NEVER prompts. Parallel workers must not show UI dialogs (they run on
    // worker threads and a prompt from each would spam the user).
    static const char* LibarchiveWorkerPassphraseCallback(struct archive*, void* client_data)
    {
        ArchivePasswordContext* ctx = reinterpret_cast<ArchivePasswordContext*>(client_data);
        if (!ctx || ctx->canceled || ctx->passphraseUtf8.empty()) return nullptr;
        return ctx->passphraseUtf8.c_str();
    }

    // Shared state across libarchive extraction worker threads (same pattern as
    // the UnRAR parallel path). Workers only update the atomics; the calling
    // (UI) thread reports progress while pumping messages.
    struct LibarchiveSharedState
    {
        std::atomic<uint64_t> processedBytes{ 0 };
        std::atomic<uint32_t> processedFiles{ 0 };
        uint64_t totalBytes = 0;
        uint32_t totalFiles = 0;
        std::atomic<bool> canceled{ false };
        ProgressCallback onProgress = nullptr;
        CancelCallback isCanceled = nullptr;
        std::chrono::steady_clock::time_point startTime;
        bool reportFromCallback = true;
        std::mutex progressMutex;
        std::chrono::steady_clock::time_point lastProgressTime;
        uint64_t nextProgressBytes = 0;
        std::wstring lastFile;
        std::mutex errorMutex;
        std::vector<std::wstring> errorList;

        void AddError(const std::wstring& msg)
        {
            std::lock_guard<std::mutex> lock(errorMutex);
            errorList.push_back(msg);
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
            info.statusMessage = L"압축 푸는 중: " + info.currentFile;
            onProgress(info);
        }

        void ReportFinal(bool hasError)
        {
            if (!onProgress) return;
            std::lock_guard<std::mutex> lock(progressMutex);
            ProgressInfo info;
            info.currentFile = hasError ? L"오류 발생" : L"완료";
            info.processedBytes = processedBytes.load();
            info.totalBytes = totalBytes > 0 ? totalBytes : processedBytes.load();
            info.processedFiles = processedFiles.load();
            info.totalFiles = totalFiles > 0 ? totalFiles : processedFiles.load();
            info.speedBytesPerSec = 0.0;
            info.remainingSeconds = 0.0;
            info.statusMessage = hasError ? L"일부 파일 압축 풀기 실패" : L"압축 풀기 완료";
            onProgress(info);
        }
    };

    // One libarchive worker: extracts the extractable files whose index (header
    // order, counting only non-directory files matching the filter) is in
    // [startIdx, endIdx). Each worker opens its own archive handle, so files are
    // decompressed in parallel. Only safe for random-access formats (no outer
    // compression filter, not 7z-solid); the caller decides.
    static bool LibarchiveExtractWorker(
        const std::wstring& archivePath,
        const std::wstring& destDir,
        const std::unordered_set<std::wstring>& targetSet,
        bool hasFilter,
        const std::string& codepage,
        const std::wstring& stripPrefix,
        const ArchivePasswordContext& basePwdCtx,
        HWND hWndOwner,
        LibarchiveSharedState& shared,
        uint32_t startIdx,
        uint32_t endIdx)
    {
        UINT cpId = EncodingHelper::NameToCodepage(ResolveCodepage(codepage));

        ArchivePasswordContext pwdCtx = basePwdCtx;
        pwdCtx.hWndOwner = hWndOwner;
        pwdCtx.archivePath = archivePath;

        struct archive* a = archive_read_new();
        archive_read_support_filter_all(a);
        archive_read_support_format_all(a);
        archive_read_set_passphrase_callback(a, &pwdCtx, LibarchiveWorkerPassphraseCallback);
        if (!pwdCtx.passphraseUtf8.empty())
        {
            archive_read_add_passphrase(a, pwdCtx.passphraseUtf8.c_str());
        }
        ConfigureReaderCharset(a, codepage);

        if (ArchiveEngine::OpenArchiveRead(a, archivePath, 1024 * 1024) != ARCHIVE_OK)
        {
            const char* err = archive_error_string(a);
            shared.AddError(err ? PathHelper::Utf8ToWide(err) : L"아카이브를 열 수 없습니다.");
            archive_read_free(a);
            return false;
        }

        std::wstring normPrefix;
        if (!stripPrefix.empty())
        {
            normPrefix = PathHelper::Normalize(stripPrefix);
            while (!normPrefix.empty() && normPrefix.back() == L'\\') normPrefix.pop_back();
        }

        struct archive_entry* entry = nullptr;
        uint32_t fileIndex = 0;
        bool ok = true;

        while (archive_read_next_header(a, &entry) == ARCHIVE_OK)
        {
            if (shared.canceled.load() || (shared.isCanceled && shared.isCanceled()))
            {
                shared.canceled.store(true);
                break;
            }

            std::wstring rawPath = GetEntryPath(entry, cpId);
            if (rawPath.empty()) continue;

            bool isDir = (archive_entry_filetype(entry) == AE_IFDIR) || (rawPath.back() == L'\\');
            std::wstring safeRelative = PathHelper::SanitizeRelativePath(rawPath);
            if (safeRelative.empty()) continue;

            if (hasFilter)
            {
                std::wstring norm = safeRelative;
                while (!norm.empty() && norm.back() == L'\\') norm.pop_back();

                bool match = false;
                for (const auto& target : targetSet)
                {
                    if (norm == target || norm.rfind(target + L"\\", 0) == 0)
                    {
                        match = true;
                        break;
                    }
                }
                if (!match) continue;
            }

            std::wstring outRelative = ApplyStripPrefix(safeRelative, normPrefix, isDir);

            std::wstring targetFullPath = PathHelper::Combine(destDir, outRelative);

            if (isDir)
            {
                PathHelper::EnsureDirectoryExists(targetFullPath);
                continue;
            }

            uint32_t myIndex = fileIndex++;
            if (myIndex < startIdx) continue; // skip: another worker owns it
            if (myIndex >= endIdx) break;     // past this worker's range

            PathHelper::EnsureDirectoryExists(PathHelper::GetDirectory(targetFullPath));

            HANDLE hOut = CreateFileW(
                targetFullPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                NULL);

            if (hOut == INVALID_HANDLE_VALUE)
            {
                DWORD gle = GetLastError();
                shared.AddError(safeRelative + L": 파일 생성 실패 (오류 코드: " + std::to_wstring(gle) + L")");
                ok = false;
                continue;
            }

            {
                std::lock_guard<std::mutex> lock(shared.progressMutex);
                shared.lastFile = PathHelper::GetFileName(safeRelative);
            }

            const void* buff = nullptr;
            size_t size = 0;
            la_int64_t offset = 0;

            int blockRet = ARCHIVE_OK;
            la_int64_t declaredSize = archive_entry_size(entry);
            bool hasDeclaredSize = archive_entry_size_is_set(entry) != 0;
            uint64_t entryWritten = 0;

            while ((blockRet = archive_read_data_block(a, &buff, &size, &offset)) == ARCHIVE_OK)
            {
                if (shared.canceled.load() || (shared.isCanceled && shared.isCanceled()))
                {
                    shared.canceled.store(true);
                    CloseHandle(hOut);
                    archive_read_free(a);
                    return false;
                }

                DWORD written = 0;
                WriteFile(hOut, buff, static_cast<DWORD>(size), &written, NULL);
                entryWritten += written;
                shared.processedBytes.fetch_add(written);
                if (shared.reportFromCallback)
                {
                    shared.ReportProgress(PathHelper::GetFileName(safeRelative));
                }
            }

            CloseHandle(hOut);

            if (blockRet != ARCHIVE_OK && blockRet != ARCHIVE_EOF)
            {
                const char* err = archive_error_string(a);
                std::wstring errStr = err ? PathHelper::Utf8ToWide(err) : L"데이터 블록 읽기 실패";
                shared.AddError(safeRelative + L": " + errStr);
                ok = false;
            }
            else if (hasDeclaredSize && declaredSize > 0 && entryWritten < static_cast<uint64_t>(declaredSize))
            {
                std::wstring errStr = L"아카이브가 손상되었거나 끝부분이 잘려 있습니다 (선언: " +
                    PathHelper::FormatFileSize(declaredSize) + L", 실제: " +
                    PathHelper::FormatFileSize(entryWritten) + L")";
                shared.AddError(safeRelative + L": " + errStr);
                ok = false;
            }

            shared.processedFiles.fetch_add(1);
        }

        archive_read_free(a);
        return ok && !shared.canceled.load();
    }

    bool ArchiveEngine::ExtractSelected(
        const std::wstring& archivePath,
        const std::wstring& destDir,
        const std::vector<std::wstring>& targetPaths,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        const std::string& codepage,
        HWND hWndOwner,
        const std::string& defaultPassphrase,
        const std::wstring& stripPrefix)
    {
        // 웹에서 다운로드된 압축 파일의 인터넷 출처 차단 태그(Zone.Identifier) 자동 해제
        PathHelper::UnblockFile(archivePath);
        for (const auto& vol : PathHelper::GetVolumeFiles(archivePath))
        {
            PathHelper::UnblockFile(vol);
        }

        if (EzcEngine::IsEzcArchive(archivePath))
        {
            return EzcEngine::ExtractSelected(
                archivePath,
                destDir,
                targetPaths,
                onProgress,
                isCanceled,
                outErrorMessage,
                hWndOwner,
                defaultPassphrase,
                stripPrefix);
        }

        if (UnrarEngine::IsRarArchive(archivePath))
        {
            return UnrarEngine::ExtractSelected(
                archivePath,
                destDir,
                targetPaths,
                onProgress,
                isCanceled,
                outErrorMessage,
                hWndOwner,
                defaultPassphrase,
                stripPrefix);
        }

        if (UnEggEngine::IsEggOrAlzArchive(archivePath))
        {
            return UnEggEngine::ExtractSelected(
                archivePath,
                destDir,
                targetPaths,
                onProgress,
                isCanceled,
                outErrorMessage,
                hWndOwner,
                defaultPassphrase,
                stripPrefix);
        }

        if (SevenZipEngine::IsSevenZipArchive(archivePath))
        {
            return SevenZipEngine::ExtractSelected(
                archivePath,
                destDir,
                targetPaths,
                onProgress,
                isCanceled,
                outErrorMessage,
                hWndOwner,
                defaultPassphrase,
                stripPrefix);
        }

        PathHelper::EnsureDirectoryExists(destDir);

        ArchivePasswordContext pwdCtx;
        pwdCtx.hWndOwner = hWndOwner;
        pwdCtx.archivePath = archivePath;
        pwdCtx.passphraseUtf8 = defaultPassphrase;

        std::unordered_set<std::wstring> targetSet;
        for (const auto& t : targetPaths)
        {
            targetSet.insert(PathHelper::Normalize(t));
        }
        bool hasFilter = !targetSet.empty();

        UINT cpId = EncodingHelper::NameToCodepage(ResolveCodepage(codepage));

        // 1. First pass to calculate total bytes and file count
        uint64_t totalBytes = 0;
        uint32_t totalFiles = 0;
        bool anyEncrypted = false;
        int scanFormat = 0;
        int scanFilter = 0;
        bool scanSawHeader = false;
        {
            struct archive* aScan = archive_read_new();
            archive_read_support_filter_all(aScan);
            archive_read_support_format_all(aScan);
            archive_read_set_passphrase_callback(aScan, &pwdCtx, ArchivePassphraseCallback);
            if (!pwdCtx.passphraseUtf8.empty())
            {
                archive_read_add_passphrase(aScan, pwdCtx.passphraseUtf8.c_str());
            }
            ConfigureReaderCharset(aScan, codepage);

            if (OpenArchiveRead(aScan, archivePath, 1024 * 512) == ARCHIVE_OK)
            {
                struct archive_entry* entry = nullptr;
                while (archive_read_next_header(aScan, &entry) == ARCHIVE_OK)
                {
                    if (!scanSawHeader)
                    {
                        scanSawHeader = true;
                        scanFormat = archive_format(aScan);
                        scanFilter = archive_filter_code(aScan, 0);
                    }
                    if (archive_entry_is_encrypted(entry)) anyEncrypted = true;

                    std::wstring p = GetEntryPath(entry, cpId);
                    if (p.empty()) continue;

                    bool isDir = (archive_entry_filetype(entry) == AE_IFDIR) || (p.back() == L'\\');
                    std::wstring safeRel = PathHelper::SanitizeRelativePath(p);
                    if (safeRel.empty()) continue;

                    if (hasFilter)
                    {
                        std::wstring norm = safeRel;
                        while (!norm.empty() && norm.back() == L'\\') norm.pop_back();

                        bool match = false;
                        for (const auto& target : targetSet)
                        {
                            if (norm == target || norm.rfind(target + L"\\", 0) == 0)
                            {
                                match = true;
                                break;
                            }
                        }
                        if (!match) continue;
                    }

                    if (!isDir)
                    {
                        totalBytes += archive_entry_size(entry);
                        totalFiles++;
                    }
                }
            }
            archive_read_free(aScan);
        }

        // 2. Resolve the password once (if any entry is encrypted and we don't
        // have one yet) so parallel workers never need to prompt from their threads.
        if (anyEncrypted && pwdCtx.passphraseUtf8.empty())
        {
            std::string inputPass;
            HWND hParent = hWndOwner ? hWndOwner : GetActiveWindow();
            if (PasswordDlg::Prompt(hParent, archivePath, inputPass))
            {
                pwdCtx.passphraseUtf8 = inputPass;
            }
            else
            {
                if (outErrorMessage) *outErrorMessage = L"사용자가 암호 입력을 취소했습니다.";
                return false;
            }
        }

        // 3. Decide worker count. Parallel extraction opens one libarchive handle
        // per thread and splits the file list. It is only safe when the archive
        // supports random access: no outer compression filter (a tar.gz is one
        // continuous stream, so workers would redundantly decompress everything
        // before their range) and not a 7z (solid archives behave the same way).
        unsigned threadCount = 1;
        if (scanSawHeader && totalFiles >= 8 &&
            scanFilter == ARCHIVE_FILTER_NONE && scanFormat != ARCHIVE_FORMAT_7ZIP)
        {
            unsigned hw = std::thread::hardware_concurrency();
            if (hw == 0) hw = 4;
            threadCount = std::min<unsigned>(hw, 16);
            threadCount = std::min<unsigned>(threadCount, totalFiles);
        }

        if (threadCount > 1)
        {
            // Parallel path: workers only update the atomic counters. The calling
            // (UI) thread waits while pumping window messages and reports progress
            // itself every 100 ms (same pattern as the UnRAR parallel path).
            LibarchiveSharedState shared;
            shared.totalBytes = totalBytes;
            shared.totalFiles = totalFiles;
            shared.onProgress = onProgress;
            shared.isCanceled = isCanceled;
            shared.startTime = std::chrono::steady_clock::now();
            shared.lastProgressTime = shared.startTime;
            shared.nextProgressBytes = 0;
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
                    results[i] = LibarchiveExtractWorker(
                        archivePath, destDir, targetSet, hasFilter, codepage,
                        stripPrefix, pwdCtx, hWndOwner, shared, startIdx, endIdx) ? 1 : 0;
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
                MSG msg;
                while (PeekMessageW(&msg, NULL, 0, 0, PM_REMOVE))
                {
                    TranslateMessage(&msg);
                    DispatchMessageW(&msg);
                }
                auto now = std::chrono::steady_clock::now();
                if (std::chrono::duration_cast<std::chrono::milliseconds>(now - lastReport).count() >= 100)
                {
                    lastReport = now;
                    shared.ReportProgress(L"");
                }
                if (shared.canceled.load()) break;
            }
            for (auto& t : workers) if (t.joinable()) t.join();

            bool success = true;
            for (char r : results) if (!r) success = false;
            bool hasError = !shared.errorList.empty();
            shared.ReportFinal(hasError);

            if (shared.canceled.load())
            {
                if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
                return false;
            }
            if (!success || hasError)
            {
                if (outErrorMessage && hasError)
                {
                    std::wstring combined;
                    for (size_t i = 0; i < shared.errorList.size(); ++i)
                    {
                        if (i > 0) combined += L"\n";
                        combined += shared.errorList[i];
                        if (i >= 2 && shared.errorList.size() > 3)
                        {
                            combined += L"\n... 외 " + std::to_wstring(shared.errorList.size() - 3) + L"개 파일 오류";
                            break;
                        }
                    }
                    *outErrorMessage = combined;
                }
                else if (outErrorMessage && !success)
                {
                    *outErrorMessage = L"일부 파일 압축 풀기 실패";
                }
                return false;
            }
            return true;
        }

        // 2b. Sequential extraction (existing code path, unchanged)
        struct archive* a = archive_read_new();
        archive_read_support_filter_all(a);
        archive_read_support_format_all(a);
        archive_read_set_passphrase_callback(a, &pwdCtx, ArchivePassphraseCallback);
        if (!pwdCtx.passphraseUtf8.empty())
        {
            archive_read_add_passphrase(a, pwdCtx.passphraseUtf8.c_str());
        }
        ConfigureReaderCharset(a, codepage);

        if (OpenArchiveRead(a, archivePath, 1024 * 1024) != ARCHIVE_OK)
        {
            archive_read_free(a);
            if (SevenZipEngine::IsSevenZipArchive(archivePath))
            {
                return SevenZipEngine::ExtractSelected(
                    archivePath,
                    destDir,
                    targetPaths,
                    onProgress,
                    isCanceled,
                    outErrorMessage,
                    hWndOwner,
                    defaultPassphrase,
                    stripPrefix);
            }

            if (outErrorMessage)
            {
                const char* err = archive_error_string(a);
                *outErrorMessage = err ? PathHelper::Utf8ToWide(err) : L"아카이브를 열 수 없습니다.";
            }
            return false;
        }

        uint64_t processedBytes = 0;
        uint32_t processedFiles = 0;
        auto startTime = std::chrono::steady_clock::now();
        auto lastProgressUpdate = startTime;
        uint64_t nextProgressBytes = 2 * 1024 * 1024;

        bool hasExtractionError = false;
        std::vector<std::wstring> errorList;

        struct archive_entry* entry = nullptr;
        while (archive_read_next_header(a, &entry) == ARCHIVE_OK)
        {
            if (isCanceled && isCanceled())
            {
                archive_read_free(a);
                if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
                return false;
            }

            if (pwdCtx.canceled)
            {
                hasExtractionError = true;
                errorList.push_back(L"사용자가 암호 입력을 취소했습니다.");
                break;
            }

            std::wstring rawPath = GetEntryPath(entry, cpId);
            if (rawPath.empty()) continue;

            bool isDir = (archive_entry_filetype(entry) == AE_IFDIR) || (rawPath.back() == L'\\');
            std::wstring safeRelative = PathHelper::SanitizeRelativePath(rawPath);
            if (safeRelative.empty()) continue;

            if (hasFilter)
            {
                std::wstring norm = safeRelative;
                while (!norm.empty() && norm.back() == L'\\') norm.pop_back();

                bool match = false;
                for (const auto& target : targetSet)
                {
                    if (norm == target || norm.rfind(target + L"\\", 0) == 0)
                    {
                        match = true;
                        break;
                    }
                }
                if (!match) continue;
            }

            std::wstring normPrefix;
            if (!stripPrefix.empty())
            {
                normPrefix = PathHelper::Normalize(stripPrefix);
                while (!normPrefix.empty() && normPrefix.back() == L'\\') normPrefix.pop_back();
            }
            std::wstring outRelative = ApplyStripPrefix(safeRelative, normPrefix, isDir);

            std::wstring targetFullPath = PathHelper::Combine(destDir, outRelative);

            if (isDir)
            {
                PathHelper::EnsureDirectoryExists(targetFullPath);
                continue;
            }

            PathHelper::EnsureDirectoryExists(PathHelper::GetDirectory(targetFullPath));

            HANDLE hOut = CreateFileW(
                targetFullPath.c_str(),
                GENERIC_WRITE,
                0,
                NULL,
                CREATE_ALWAYS,
                FILE_ATTRIBUTE_NORMAL | FILE_FLAG_SEQUENTIAL_SCAN,
                NULL);

            if (hOut == INVALID_HANDLE_VALUE)
            {
                DWORD gle = GetLastError();
                hasExtractionError = true;
                errorList.push_back(safeRelative + L": 파일 생성 실패 (오류 코드: " + std::to_wstring(gle) + L")");
                continue;
            }

            const void* buff = nullptr;
            size_t size = 0;
            la_int64_t offset = 0;

            int blockRet = ARCHIVE_OK;
            la_int64_t declaredSize = archive_entry_size(entry);
            bool hasDeclaredSize = archive_entry_size_is_set(entry) != 0;
            uint64_t entryWritten = 0;

            while ((blockRet = archive_read_data_block(a, &buff, &size, &offset)) == ARCHIVE_OK)
            {
                if (isCanceled && isCanceled())
                {
                    CloseHandle(hOut);
                    archive_read_free(a);
                    if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
                    return false;
                }

                DWORD written = 0;
                WriteFile(hOut, buff, static_cast<DWORD>(size), &written, NULL);
                entryWritten += written;
                processedBytes += written;

                if (onProgress)
                {
                    auto now = std::chrono::steady_clock::now();
                    auto msElapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - lastProgressUpdate).count();
                    if (msElapsed >= 60 || processedBytes >= nextProgressBytes)
                    {
                        lastProgressUpdate = now;
                        nextProgressBytes = processedBytes + (2 * 1024 * 1024);

                        double elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count() / 1000.0;
                        double speed = (elapsed > 0.05) ? (processedBytes / elapsed) : 0.0;
                        double remaining = (speed > 0.0 && totalBytes > processedBytes) ? ((totalBytes - processedBytes) / speed) : 0.0;

                        ProgressInfo info;
                        info.currentFile = PathHelper::GetFileName(safeRelative);
                        info.processedBytes = processedBytes;
                        info.totalBytes = totalBytes > 0 ? totalBytes : processedBytes;
                        info.processedFiles = processedFiles;
                        info.totalFiles = totalFiles > 0 ? totalFiles : processedFiles;
                        info.speedBytesPerSec = speed;
                        info.remainingSeconds = remaining;
                        info.statusMessage = L"압축 푸는 중: " + info.currentFile;
                        onProgress(info);
                    }
                }
            }

            CloseHandle(hOut);

            if (blockRet != ARCHIVE_OK && blockRet != ARCHIVE_EOF)
            {
                hasExtractionError = true;
                const char* err = archive_error_string(a);
                std::wstring errStr = err ? PathHelper::Utf8ToWide(err) : L"데이터 블록 읽기 실패";
                errorList.push_back(safeRelative + L": " + errStr);
            }
            else if (hasDeclaredSize && declaredSize > 0 && entryWritten < static_cast<uint64_t>(declaredSize))
            {
                hasExtractionError = true;
                std::wstring errStr = L"아카이브가 손상되었거나 끝부분이 잘려 있습니다 (선언: " + 
                    PathHelper::FormatFileSize(declaredSize) + L", 실제: " + 
                    PathHelper::FormatFileSize(entryWritten) + L")";
                errorList.push_back(safeRelative + L": " + errStr);
            }

            processedFiles++;
        }

        archive_read_free(a);

        if (onProgress)
        {
            ProgressInfo doneInfo;
            doneInfo.currentFile = hasExtractionError ? L"오류 발생" : L"완료";
            doneInfo.processedBytes = processedBytes;
            doneInfo.totalBytes = totalBytes > 0 ? totalBytes : processedBytes;
            doneInfo.processedFiles = processedFiles;
            doneInfo.totalFiles = totalFiles > 0 ? totalFiles : processedFiles;
            doneInfo.speedBytesPerSec = 0.0;
            doneInfo.remainingSeconds = 0.0;
            doneInfo.statusMessage = hasExtractionError ? L"일부 파일 압축 풀기 실패" : L"압축 풀기 완료";
            onProgress(doneInfo);
        }

        if (hasExtractionError)
        {
            if (outErrorMessage)
            {
                std::wstring combined;
                for (size_t i = 0; i < errorList.size(); ++i)
                {
                    if (i > 0) combined += L"\n";
                    combined += errorList[i];
                    if (i >= 2 && errorList.size() > 3)
                    {
                        combined += L"\n... 외 " + std::to_wstring(errorList.size() - 3) + L"개 파일 오류";
                        break;
                    }
                }
                *outErrorMessage = combined;
            }
            return false;
        }

        return true;
    }

    static void CollectFilesRecursive(
        const std::wstring& rootDir,
        const std::wstring& relPrefix,
        std::vector<std::pair<std::wstring, std::wstring>>& outList)
    {
        std::wstring searchPattern = PathHelper::Combine(rootDir, L"*");
        WIN32_FIND_DATAW fd;
        HANDLE hFind = FindFirstFileW(searchPattern.c_str(), &fd);
        if (hFind == INVALID_HANDLE_VALUE) return;

        do
        {
            if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0)
                continue;

            std::wstring full = PathHelper::Combine(rootDir, fd.cFileName);
            std::wstring rel = relPrefix.empty() ? fd.cFileName : (relPrefix + L"\\" + fd.cFileName);

            if (fd.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)
            {
                CollectFilesRecursive(full, rel, outList);
            }
            else
            {
                outList.push_back({ full, rel });
            }
        } while (FindNextFileW(hFind, &fd));

        FindClose(hFind);
    }

    static std::wstring Find7zaPath()
    {
        std::wstring exeDir = PathHelper::GetExeDirectory();
        std::vector<std::wstring> candidates = {
            PathHelper::Combine(exeDir, L"7za.exe"),
            PathHelper::Combine(exeDir, L"tools\\7za.exe"),
            PathHelper::Combine(exeDir, L"..\\third_party\\tools\\x64\\7za.exe"),
            L"D:\\coding\\visualstudio\\easyzip\\third_party\\tools\\x64\\7za.exe"
        };
        for (const auto& path : candidates)
        {
            if (PathHelper::FileExists(path)) return path;
        }
        return L"";
    }

    static bool CompressWith7za(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& destArchive,
        const std::wstring& format,
        int level,
        const std::wstring& password,
        uint64_t splitSizeBytes,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage)
    {
        std::wstring exe7za = Find7zaPath();
        if (exe7za.empty())
        {
            if (outErrorMessage) *outErrorMessage = L"7-Zip 엔진(7za.exe)을 찾을 수 없습니다.";
            return false;
        }

        // 1. Calculate total bytes and file count for accurate progress and speed/remaining time
        uint64_t totalBytes = 0;
        uint32_t totalFiles = 0;
        std::vector<std::pair<std::wstring, std::wstring>> scanList;
        for (const auto& src : sourcePaths)
        {
            if (PathHelper::FileExists(src))
            {
                WIN32_FILE_ATTRIBUTE_DATA fad;
                if (GetFileAttributesExW(src.c_str(), GetFileExInfoStandard, &fad))
                {
                    totalBytes += (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                }
                totalFiles++;
            }
            else if (PathHelper::DirectoryExists(src))
            {
                CollectFilesRecursive(src, PathHelper::GetFileName(src), scanList);
            }
        }
        for (const auto& item : scanList)
        {
            WIN32_FILE_ATTRIBUTE_DATA fad;
            if (GetFileAttributesExW(item.first.c_str(), GetFileExInfoStandard, &fad))
            {
                totalBytes += (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
            }
            totalFiles++;
        }

        // 2. Create temporary UTF-8 list file
        wchar_t tempPath[MAX_PATH] = { 0 };
        GetTempPathW(MAX_PATH, tempPath);
        wchar_t listFilePath[MAX_PATH] = { 0 };
        GetTempFileNameW(tempPath, L"ez7", 0, listFilePath);

        FILE* fp = nullptr;
        _wfopen_s(&fp, listFilePath, L"wb");
        if (!fp)
        {
            if (outErrorMessage) *outErrorMessage = L"임시 작업 파일을 생성할 수 없습니다.";
            return false;
        }

        for (const auto& src : sourcePaths)
        {
            std::string u8 = PathHelper::WideToUtf8(src) + "\n";
            fwrite(u8.data(), 1, u8.size(), fp);
        }
        fclose(fp);

        // 3. Build command line
        std::wstring cmd = L"\"" + exe7za + L"\" a ";
        if (format == L"7z")
        {
            cmd += L"-t7z ";
            if (!password.empty())
            {
                cmd += L"-p\"" + password + L"\" -mhe=on ";
            }
        }
        else
        {
            cmd += L"-tzip ";
            if (!password.empty())
            {
                cmd += L"-p\"" + password + L"\" ";
            }
        }

        // Compression level
        cmd += L"-mx" + std::to_wstring(level) + L" ";

        // Multithreading, console I/O, non-interactive, and progress stream
        cmd += L"-mmt=on -sccUTF-8 -scsUTF-8 -bsp1 -y -bd ";

        // Set working directory to destination directory to avoid slow temp folder copying
        std::wstring destDir = PathHelper::GetDirectory(destArchive);
        if (!destDir.empty())
        {
            cmd += L"-w\"" + destDir + L"\" ";
        }

        // Split volume size
        if (splitSizeBytes > 0)
        {
            cmd += L"-v" + std::to_wstring(splitSizeBytes) + L"b ";
        }

        // Destination archive and list file
        cmd += L"\"" + destArchive + L"\" @\"" + listFilePath + L"\"";

        // 4. Create pipe for stdout/stderr redirection
        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
        HANDLE hReadPipe = NULL;
        HANDLE hWritePipe = NULL;
        if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0))
        {
            DeleteFileW(listFilePath);
            if (outErrorMessage) *outErrorMessage = L"파이프를 생성할 수 없습니다.";
            return false;
        }
        SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si = { sizeof(si) };
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hWritePipe;
        si.hStdError = hWritePipe;

        PROCESS_INFORMATION pi = { 0 };
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');

        BOOL success = CreateProcessW(
            NULL,
            cmdBuf.data(),
            NULL,
            NULL,
            TRUE,
            CREATE_NO_WINDOW,
            NULL,
            NULL,
            &si,
            &pi);

        CloseHandle(hWritePipe);

        if (!success)
        {
            CloseHandle(hReadPipe);
            DeleteFileW(listFilePath);
            if (outErrorMessage) *outErrorMessage = L"7-Zip 프로세스를 실행하지 못했습니다.";
            return false;
        }

        // 5. Read output asynchronously with non-blocking drain to prevent 7za freeze
        char buffer[4096];
        std::string accumulated;
        DWORD bytesRead = 0;
        bool canceled = false;
        auto startTime = std::chrono::steady_clock::now();

        while (true)
        {
            if (isCanceled && isCanceled())
            {
                canceled = true;
                TerminateProcess(pi.hProcess, 1);
                break;
            }

            DWORD bytesAvail = 0;
            bool hadData = false;
            while (PeekNamedPipe(hReadPipe, NULL, 0, NULL, &bytesAvail, NULL) && bytesAvail > 0)
            {
                hadData = true;
                if (ReadFile(hReadPipe, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0)
                {
                    buffer[bytesRead] = '\0';
                    accumulated += buffer;

                    size_t pctPos = accumulated.rfind('%');
                    if (pctPos != std::string::npos && pctPos > 0)
                    {
                        size_t start = pctPos - 1;
                        while (start > 0 && isdigit(static_cast<unsigned char>(accumulated[start]))) start--;
                        if (!isdigit(static_cast<unsigned char>(accumulated[start]))) start++;
                        if (start < pctPos)
                        {
                            int pct = std::atoi(accumulated.substr(start, pctPos - start).c_str());
                            if (pct >= 0 && pct <= 100 && onProgress)
                            {
                                uint64_t processedBytes = (totalBytes > 0) ? (totalBytes * pct / 100) : pct;
                                auto now = std::chrono::steady_clock::now();
                                double elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count() / 1000.0;
                                double speed = (elapsed > 0.05 && processedBytes > 0) ? (processedBytes / elapsed) : 0.0;
                                double remaining = (speed > 0.0 && totalBytes > processedBytes) ? ((totalBytes - processedBytes) / speed) : 0.0;

                                ProgressInfo info;
                                info.processedBytes = processedBytes;
                                info.totalBytes = totalBytes > 0 ? totalBytes : processedBytes;
                                info.processedFiles = (totalFiles * pct) / 100;
                                info.totalFiles = totalFiles > 0 ? totalFiles : 1;
                                info.speedBytesPerSec = speed;
                                info.remainingSeconds = remaining;
                                info.statusMessage = L"압축하는 중... " + std::to_wstring(pct) + L"% (" +
                                    PathHelper::FormatFileSize(processedBytes) + L" / " +
                                    PathHelper::FormatFileSize(totalBytes) + L")";
                                onProgress(info);
                            }
                        }
                    }

                    if (accumulated.size() > 8192)
                    {
                        accumulated = accumulated.substr(accumulated.size() - 4096);
                    }
                }
            }

            DWORD waitRes = WaitForSingleObject(pi.hProcess, hadData ? 0 : 10);
            if (waitRes == WAIT_OBJECT_0)
            {
                break;
            }
        }

        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        CloseHandle(hReadPipe);
        DeleteFileW(listFilePath);

        if (canceled)
        {
            DeleteFileW(destArchive.c_str());
            if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
            return false;
        }

        if (exitCode != 0 && exitCode != 1)
        {
            DeleteFileW(destArchive.c_str());
            if (outErrorMessage)
            {
                *outErrorMessage = L"7-Zip 압축 실패 (종료 코드: " + std::to_wstring(exitCode) + L")";
            }
            return false;
        }

        return true;
    }

    bool ArchiveEngine::Compress(
        const std::vector<std::wstring>& sourcePaths,
        const std::wstring& destArchive,
        const std::wstring& format,
        int level,
        const std::wstring& password,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        uint64_t splitSizeBytes)
    {
        // 1. If split volume is requested for ZIP format, use native ZipSplitEngine (.z01, .z02, ..., .zip)
        if (format == L"zip" && splitSizeBytes > 0)
        {
            return ZipSplitEngine::CompressSpannedZip(
                sourcePaths,
                destArchive,
                level,
                splitSizeBytes,
                onProgress,
                isCanceled,
                outErrorMessage);
        }

        // 2. If 7z format, delegate to 7za
        if (format == L"7z")
        {
            return CompressWith7za(
                sourcePaths,
                destArchive,
                format,
                level,
                password,
                splitSizeBytes,
                onProgress,
                isCanceled,
                outErrorMessage);
        }
        PathHelper::EnsureDirectoryExists(PathHelper::GetDirectory(destArchive));

        std::vector<std::pair<std::wstring, std::wstring>> filesToPack;
        uint64_t totalBytes = 0;

        for (const auto& src : sourcePaths)
        {
            if (PathHelper::FileExists(src))
            {
                WIN32_FILE_ATTRIBUTE_DATA fad;
                if (GetFileAttributesExW(src.c_str(), GetFileExInfoStandard, &fad))
                {
                    uint64_t sz = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                    totalBytes += sz;
                }
                filesToPack.push_back({ src, PathHelper::GetFileName(src) });
            }
            else if (PathHelper::DirectoryExists(src))
            {
                std::wstring folderName = PathHelper::GetFileName(src);
                CollectFilesRecursive(src, folderName, filesToPack);
            }
        }

        if (filesToPack.empty())
        {
            if (outErrorMessage) *outErrorMessage = L"압축할 파일이 선택되지 않았습니다.";
            return false;
        }

        // Calculate total bytes
        totalBytes = 0;
        for (const auto& item : filesToPack)
        {
            WIN32_FILE_ATTRIBUTE_DATA fad;
            if (GetFileAttributesExW(item.first.c_str(), GetFileExInfoStandard, &fad))
            {
                uint64_t sz = (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                totalBytes += sz;
            }
        }

        struct archive* a = archive_write_new();
        if (!password.empty())
        {
            std::string passUtf8 = PathHelper::WideToUtf8(password);
            archive_write_set_passphrase(a, passUtf8.c_str());
        }

        if (format == L"7z")
        {
            archive_write_set_format_7zip(a);
        }
        else if (format == L"tar")
        {
            archive_write_set_format_gnutar(a);
        }
        else
        {
            archive_write_set_format_zip(a);
            // Ensure UTF-8 filenames in ZIP archives
            archive_write_set_format_option(a, "zip", "hdrcharset", "UTF-8");
            if (!password.empty())
            {
                archive_write_set_format_option(a, "zip", "encryption", "zipcrypt");
            }

            if (level == 0)
            {
                archive_write_set_format_option(a, "zip", "compression", "store");
            }
            else if (level <= 3)
            {
                archive_write_set_format_option(a, "zip", "compression", "fast");
            }
            else
            {
                archive_write_set_format_option(a, "zip", "compression", "deflate");
            }
        }

        if (archive_write_open_filename_w(a, destArchive.c_str()) != ARCHIVE_OK)
        {
            if (outErrorMessage)
            {
                const char* err = archive_error_string(a);
                *outErrorMessage = err ? PathHelper::Utf8ToWide(err) : L"대상 아카이브를 생성할 수 없습니다.";
            }
            archive_write_free(a);
            return false;
        }

        uint64_t processedBytes = 0;
        uint32_t processedFiles = 0;
        uint32_t totalFiles = static_cast<uint32_t>(filesToPack.size());
        auto startTime = std::chrono::steady_clock::now();

        std::vector<char> buffer(4 * 1024 * 1024); // 4MB high-speed chunk buffer

        for (const auto& item : filesToPack)
        {
            if (isCanceled && isCanceled())
            {
                archive_write_close(a);
                archive_write_free(a);
                DeleteFileW(destArchive.c_str());
                if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
                return false;
            }

            HANDLE hFile = CreateFileW(
                item.first.c_str(),
                GENERIC_READ,
                FILE_SHARE_READ,
                NULL,
                OPEN_EXISTING,
                FILE_ATTRIBUTE_NORMAL,
                NULL);

            if (hFile == INVALID_HANDLE_VALUE) continue;

            LARGE_INTEGER liSize;
            GetFileSizeEx(hFile, &liSize);

            FILETIME ftWrite;
            GetFileTime(hFile, NULL, NULL, &ftWrite);
            ULARGE_INTEGER uli;
            uli.LowPart = ftWrite.dwLowDateTime;
            uli.HighPart = ftWrite.dwHighDateTime;
            time_t unixTime = static_cast<time_t>((uli.QuadPart - 116444736000000000) / 10000000);

            struct archive_entry* entry = archive_entry_new();
            archive_entry_copy_pathname_w(entry, item.second.c_str());
            archive_entry_set_size(entry, liSize.QuadPart);
            archive_entry_set_filetype(entry, AE_IFREG);
            archive_entry_set_perm(entry, 0644);
            archive_entry_set_mtime(entry, unixTime, 0);

            archive_write_header(a, entry);

            DWORD bytesRead = 0;
            while (ReadFile(hFile, buffer.data(), static_cast<DWORD>(buffer.size()), &bytesRead, NULL) && bytesRead > 0)
            {
                if (isCanceled && isCanceled())
                {
                    CloseHandle(hFile);
                    archive_entry_free(entry);
                    archive_write_close(a);
                    archive_write_free(a);
                    DeleteFileW(destArchive.c_str());
                    if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
                    return false;
                }

                archive_write_data(a, buffer.data(), bytesRead);
                processedBytes += bytesRead;

                if (onProgress)
                {
                    auto now = std::chrono::steady_clock::now();
                    double elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count() / 1000.0;
                    double speed = (elapsed > 0.05) ? (processedBytes / elapsed) : 0.0;
                    double remaining = (speed > 0.0 && totalBytes > processedBytes) ? ((totalBytes - processedBytes) / speed) : 0.0;

                    ProgressInfo info;
                    info.currentFile = PathHelper::GetFileName(item.second);
                    info.processedBytes = processedBytes;
                    info.totalBytes = totalBytes > 0 ? totalBytes : processedBytes;
                    info.processedFiles = processedFiles;
                    info.totalFiles = totalFiles;
                    info.speedBytesPerSec = speed;
                    info.remainingSeconds = remaining;
                    info.statusMessage = L"압축하는 중: " + info.currentFile;
                    onProgress(info);
                }
            }

            CloseHandle(hFile);
            archive_entry_free(entry);
            processedFiles++;
        }

        archive_write_close(a);
        archive_write_free(a);

        if (onProgress)
        {
            ProgressInfo doneInfo;
            doneInfo.currentFile = L"완료";
            doneInfo.processedBytes = processedBytes;
            doneInfo.totalBytes = totalBytes > 0 ? totalBytes : processedBytes;
            doneInfo.processedFiles = processedFiles;
            doneInfo.totalFiles = totalFiles;
            doneInfo.speedBytesPerSec = 0.0;
            doneInfo.remainingSeconds = 0.0;
            doneInfo.statusMessage = L"압축 완료";
            onProgress(doneInfo);
        }

        return true;
    }

    bool ArchiveEngine::TestArchive(
        const std::wstring& archivePath,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        const std::string& codepage,
        HWND hWndOwner)
    {
        if (EzcEngine::IsEzcArchive(archivePath))
        {
            return EzcEngine::TestArchive(archivePath, onProgress, isCanceled, outErrorMessage, hWndOwner);
        }

        if (UnrarEngine::IsRarArchive(archivePath))
        {
            return UnrarEngine::TestArchive(archivePath, onProgress, isCanceled, outErrorMessage, hWndOwner);
        }

        if (UnEggEngine::IsEggOrAlzArchive(archivePath))
        {
            return UnEggEngine::TestArchive(archivePath, onProgress, isCanceled, outErrorMessage, hWndOwner);
        }

        struct archive* a = archive_read_new();
        archive_read_support_filter_all(a);
        archive_read_support_format_all(a);

        ArchivePasswordContext pwdCtx;
        pwdCtx.hWndOwner = hWndOwner;
        pwdCtx.archivePath = archivePath;
        archive_read_set_passphrase_callback(a, &pwdCtx, ArchivePassphraseCallback);

        ConfigureReaderCharset(a, codepage);

        if (OpenArchiveRead(a, archivePath, 1024 * 512) != ARCHIVE_OK)
        {
            if (outErrorMessage)
            {
                const char* err = archive_error_string(a);
                *outErrorMessage = err ? PathHelper::Utf8ToWide(err) : L"아카이브를 열 수 없습니다.";
            }
            archive_read_free(a);
            return false;
        }

        UINT cpId = EncodingHelper::NameToCodepage(ResolveCodepage(codepage));
        struct archive_entry* entry = nullptr;
        uint32_t count = 0;
        std::vector<char> dummy(256 * 1024);

        while (archive_read_next_header(a, &entry) == ARCHIVE_OK)
        {
            if (isCanceled && isCanceled())
            {
                archive_read_free(a);
                if (outErrorMessage) *outErrorMessage = L"테스트가 취소되었습니다.";
                return false;
            }

            if (pwdCtx.canceled)
            {
                archive_read_free(a);
                if (outErrorMessage) *outErrorMessage = L"사용자가 암호 입력을 취소했습니다.";
                return false;
            }

            std::wstring p = GetEntryPath(entry, cpId);
            while (archive_read_data(a, dummy.data(), dummy.size()) > 0)
            {
                // read through
            }
            count++;

            if (onProgress)
            {
                ProgressInfo info;
                info.currentFile = PathHelper::GetFileName(p);
                info.processedFiles = count;
                info.statusMessage = L"테스트 중: " + info.currentFile;
                onProgress(info);
            }
        }

        archive_read_free(a);
        return true;
    }
}

