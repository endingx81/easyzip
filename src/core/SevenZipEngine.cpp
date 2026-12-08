#include "SevenZipEngine.h"
#include "PathHelper.h"
#include "PasswordDlg.h"
#include <chrono>
#include <sstream>
#include <algorithm>
#include <unordered_set>

namespace EasyZip
{
    static std::wstring Get7zaPath()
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

    bool SevenZipEngine::IsSevenZipArchive(const std::wstring& path)
    {
        std::wstring ext = PathHelper::GetExtension(path);
        std::transform(ext.begin(), ext.end(), ext.begin(), ::towlower);
        if (ext == L".7z" || ext == L".001")
        {
            return true;
        }

        // Check 7z magic bytes: 37 7A BC AF 27 1C
        HANDLE hFile = CreateFileW(path.c_str(), GENERIC_READ, FILE_SHARE_READ, NULL, OPEN_EXISTING, 0, NULL);
        if (hFile == INVALID_HANDLE_VALUE) return false;

        unsigned char buf[6] = { 0 };
        DWORD bytesRead = 0;
        BOOL ok = ReadFile(hFile, buf, sizeof(buf), &bytesRead, NULL);
        CloseHandle(hFile);

        if (ok && bytesRead >= 6)
        {
            if (buf[0] == 0x37 && buf[1] == 0x7A && buf[2] == 0xBC &&
                buf[3] == 0xAF && buf[4] == 0x27 && buf[5] == 0x1C)
            {
                return true;
            }
        }

        return false;
    }

    static bool Execute7zaCapture(
        const std::wstring& cmd,
        std::string& outStdout,
        DWORD& outExitCode,
        CancelCallback isCanceled = nullptr)
    {
        outStdout.clear();
        outExitCode = 0;

        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
        HANDLE hReadPipe = NULL;
        HANDLE hWritePipe = NULL;
        if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0)) return false;
        SetHandleInformation(hReadPipe, HANDLE_FLAG_INHERIT, 0);

        STARTUPINFOW si = { sizeof(si) };
        si.dwFlags = STARTF_USESTDHANDLES | STARTF_USESHOWWINDOW;
        si.wShowWindow = SW_HIDE;
        si.hStdOutput = hWritePipe;
        si.hStdError = hWritePipe;

        PROCESS_INFORMATION pi = { 0 };
        std::vector<wchar_t> cmdBuf(cmd.begin(), cmd.end());
        cmdBuf.push_back(L'\0');

        BOOL success = CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
        CloseHandle(hWritePipe);

        if (!success)
        {
            CloseHandle(hReadPipe);
            return false;
        }

        char buffer[4096];
        DWORD bytesRead = 0;
        bool canceled = false;

        while (true)
        {
            if (isCanceled && isCanceled())
            {
                canceled = true;
                TerminateProcess(pi.hProcess, 1);
                break;
            }

            DWORD bytesAvail = 0;
            while (PeekNamedPipe(hReadPipe, NULL, 0, NULL, &bytesAvail, NULL) && bytesAvail > 0)
            {
                if (ReadFile(hReadPipe, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0)
                {
                    buffer[bytesRead] = '\0';
                    outStdout.append(buffer, bytesRead);
                }
                else break;
            }

            DWORD waitRes = WaitForSingleObject(pi.hProcess, 30);
            if (waitRes == WAIT_OBJECT_0)
            {
                // Read remaining output without blocking
                while (PeekNamedPipe(hReadPipe, NULL, 0, NULL, &bytesAvail, NULL) && bytesAvail > 0)
                {
                    if (ReadFile(hReadPipe, buffer, sizeof(buffer) - 1, &bytesRead, NULL) && bytesRead > 0)
                    {
                        buffer[bytesRead] = '\0';
                        outStdout.append(buffer, bytesRead);
                    }
                    else break;
                }
                break;
            }
        }

        GetExitCodeProcess(pi.hProcess, &outExitCode);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        CloseHandle(hReadPipe);

        if (canceled) return false;
        return true;
    }

    bool SevenZipEngine::ReadEntries(
        const std::wstring& archivePath,
        std::vector<ArchiveEntry>& outEntries,
        std::wstring& outErrorMessage,
        HWND hWndOwner,
        const std::string& defaultPassphrase,
        std::string* outPassword)
    {
        outEntries.clear();
        outErrorMessage.clear();

        std::wstring exe7za = Get7zaPath();
        if (exe7za.empty())
        {
            outErrorMessage = L"7-Zip 엔진(7za.exe)을 찾을 수 없습니다.";
            return false;
        }

        std::string password = defaultPassphrase;
        std::string stdoutStr;
        DWORD exitCode = 0;

        // Try listing with default passphrase if provided, else -p- (disables console prompt)
        std::wstring passW = PathHelper::Utf8ToWide(password);
        std::wstring cmd = L"\"" + exe7za + L"\" l -slt -sccUTF-8 ";
        if (!password.empty())
        {
            cmd += L"-p\"" + passW + L"\" ";
        }
        else
        {
            cmd += L"-p- ";
        }
        cmd += L"-y -bd \"" + archivePath + L"\"";
        Execute7zaCapture(cmd, stdoutStr, exitCode);

        // If password is required (encrypted headers or files) and first try failed
        if (exitCode != 0 || stdoutStr.find("Enter password") != std::string::npos || stdoutStr.find("Wrong password") != std::string::npos || stdoutStr.find("Cannot open encrypted archive") != std::string::npos)
        {
            HWND hParent = hWndOwner ? hWndOwner : GetActiveWindow();
            if (!PasswordDlg::Prompt(hParent, archivePath, password))
            {
                outErrorMessage = L"사용자가 암호 입력을 취소했습니다.";
                return false;
            }

            passW = PathHelper::Utf8ToWide(password);
            cmd = L"\"" + exe7za + L"\" l -slt -sccUTF-8 -p\"" + passW + L"\" -y -bd \"" + archivePath + L"\"";
            stdoutStr.clear();
            Execute7zaCapture(cmd, stdoutStr, exitCode);
        }

        if (outPassword) *outPassword = password;

        if (exitCode != 0 && exitCode != 1)
        {
            outErrorMessage = L"7-Zip 아카이브를 열 수 없습니다 (오류 코드: " + std::to_wstring(exitCode) + L").";
            return false;
        }

        // Parse -slt output
        std::istringstream stream(stdoutStr);
        std::string line;
        ArchiveEntry currentEntry;
        bool inEntry = false;
        bool hasSeenSeparator = false;

        while (std::getline(stream, line))
        {
            // Remove \r
            if (!line.empty() && line.back() == '\r') line.pop_back();

            if (line == "----------")
            {
                hasSeenSeparator = true;
                inEntry = true;
                continue;
            }

            if (!hasSeenSeparator || !inEntry) continue;

            if (line.empty())
            {
                if (!currentEntry.name.empty() || !currentEntry.fullPath.empty())
                {
                    outEntries.push_back(currentEntry);
                    currentEntry = ArchiveEntry();
                }
                continue;
            }

            size_t eq = line.find(" = ");
            if (eq == std::string::npos) continue;

            std::string key = line.substr(0, eq);
            std::string val = line.substr(eq + 3);

            if (key == "Path")
            {
                std::wstring wpath = PathHelper::Utf8ToWide(val);
                currentEntry.fullPath = PathHelper::Normalize(wpath);
                currentEntry.name = PathHelper::GetFileName(currentEntry.fullPath);
            }
            else if (key == "Size")
            {
                currentEntry.uncompressedSize = _strtoui64(val.c_str(), nullptr, 10);
            }
            else if (key == "Packed Size")
            {
                currentEntry.compressedSize = _strtoui64(val.c_str(), nullptr, 10);
            }
            else if (key == "Modified")
            {
                currentEntry.lastModifiedStr = PathHelper::Utf8ToWide(val);
            }
            else if (key == "Attributes")
            {
                if (val.find('D') != std::string::npos)
                {
                    currentEntry.isDirectory = true;
                }
            }
            else if (key == "CRC")
            {
                currentEntry.crc32Str = PathHelper::Utf8ToWide(val);
            }
            else if (key == "Encrypted")
            {
                currentEntry.isEncrypted = (val == "+");
            }
            else if (key == "Folder")
            {
                if (val == "+") currentEntry.isDirectory = true;
            }
        }

        if (!currentEntry.name.empty() || !currentEntry.fullPath.empty())
        {
            outEntries.push_back(currentEntry);
        }

        return true;
    }

    bool SevenZipEngine::ExtractAll(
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

    bool SevenZipEngine::ExtractSelected(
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
        std::wstring exe7za = Get7zaPath();
        if (exe7za.empty())
        {
            if (outErrorMessage) *outErrorMessage = L"7-Zip 엔진(7za.exe)을 찾을 수 없습니다.";
            return false;
        }

        PathHelper::EnsureDirectoryExists(destDir);

        std::string password = defaultPassphrase;
        if (password.empty())
        {
            // Test if password is required (-p- prevents hanging on stdin prompt)
            std::string testOut;
            DWORD testCode = 0;
            std::wstring testCmd = L"\"" + exe7za + L"\" t -sccUTF-8 -p- -y -bd \"" + archivePath + L"\"";
            Execute7zaCapture(testCmd, testOut, testCode, isCanceled);
            if (testCode != 0 || testOut.find("Enter password") != std::string::npos || testOut.find("Wrong password") != std::string::npos || testOut.find("Cannot open encrypted archive") != std::string::npos)
            {
                HWND hParent = hWndOwner ? hWndOwner : GetActiveWindow();
                if (!PasswordDlg::Prompt(hParent, archivePath, password))
                {
                    if (outErrorMessage) *outErrorMessage = L"사용자가 암호 입력을 취소했습니다.";
                    return false;
                }
            }
        }

        // Pre-calculate total expected uncompressed bytes and files for accurate progress & ETA
        uint64_t totalBytes = 0;
        uint32_t totalFiles = 0;
        std::vector<ArchiveEntry> entries;
        std::wstring dummyErr;
        if (ReadEntries(archivePath, entries, dummyErr, hWndOwner, password))
        {
            if (targetPaths.empty())
            {
                for (const auto& e : entries)
                {
                    if (!e.isDirectory)
                    {
                        totalBytes += e.uncompressedSize;
                        totalFiles++;
                    }
                }
            }
            else
            {
                std::unordered_set<std::wstring> targetSet(targetPaths.begin(), targetPaths.end());
                for (const auto& e : entries)
                {
                    if (targetSet.count(e.fullPath) && !e.isDirectory)
                    {
                        totalBytes += e.uncompressedSize;
                        totalFiles++;
                    }
                }
            }
        }
        if (totalBytes == 0)
        {
            auto volumes = PathHelper::GetVolumeFiles(archivePath);
            for (const auto& vol : volumes)
            {
                WIN32_FILE_ATTRIBUTE_DATA fad;
                if (GetFileAttributesExW(vol.c_str(), GetFileExInfoStandard, &fad))
                {
                    totalBytes += (static_cast<uint64_t>(fad.nFileSizeHigh) << 32) | fad.nFileSizeLow;
                }
            }
        }

        // Build command line: 7za.exe x -aoa -sccUTF-8 -bsp1 -y -bd -w"destDir" -o"destDir" "archivePath"
        std::wstring cmd = L"\"" + exe7za + L"\" x -aoa -sccUTF-8 -bsp1 -y -bd ";
        if (!password.empty())
        {
            cmd += L"-p\"" + PathHelper::Utf8ToWide(password) + L"\" ";
        }
        cmd += L"-w\"" + destDir + L"\" ";
        cmd += L"-o\"" + destDir + L"\" \"" + archivePath + L"\" ";

        std::wstring listFilePath;
        if (!targetPaths.empty())
        {
            wchar_t tempPath[MAX_PATH] = { 0 };
            GetTempPathW(MAX_PATH, tempPath);
            wchar_t tmpFile[MAX_PATH] = { 0 };
            GetTempFileNameW(tempPath, L"ezx", 0, tmpFile);
            listFilePath = tmpFile;

            FILE* fp = nullptr;
            _wfopen_s(&fp, listFilePath.c_str(), L"wb");
            if (fp)
            {
                for (const auto& tp : targetPaths)
                {
                    std::string u8 = PathHelper::WideToUtf8(tp) + "\n";
                    fwrite(u8.data(), 1, u8.size(), fp);
                }
                fclose(fp);
                cmd += L"@\"" + listFilePath + L"\"";
            }
        }

        SECURITY_ATTRIBUTES sa = { sizeof(sa), NULL, TRUE };
        HANDLE hReadPipe = NULL;
        HANDLE hWritePipe = NULL;
        if (!CreatePipe(&hReadPipe, &hWritePipe, &sa, 0))
        {
            if (!listFilePath.empty()) DeleteFileW(listFilePath.c_str());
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

        BOOL success = CreateProcessW(NULL, cmdBuf.data(), NULL, NULL, TRUE, CREATE_NO_WINDOW, NULL, NULL, &si, &pi);
        CloseHandle(hWritePipe);

        if (!success)
        {
            CloseHandle(hReadPipe);
            if (!listFilePath.empty()) DeleteFileW(listFilePath.c_str());
            if (outErrorMessage) *outErrorMessage = L"7-Zip 프로세스를 실행하지 못했습니다.";
            return false;
        }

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
                                ProgressInfo info;
                                info.totalBytes = totalBytes;
                                info.processedBytes = (totalBytes > 0) ? (totalBytes * pct / 100) : pct;
                                info.totalFiles = totalFiles;
                                info.processedFiles = (totalFiles > 0) ? (totalFiles * pct / 100) : 0;

                                auto now = std::chrono::steady_clock::now();
                                int64_t msElapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - startTime).count();
                                if (msElapsed > 100 && info.processedBytes > 0)
                                {
                                    double speed = static_cast<double>(info.processedBytes) / (msElapsed / 1000.0);
                                    info.speedBytesPerSec = speed;
                                    if (speed > 0 && info.processedBytes < info.totalBytes)
                                    {
                                        info.remainingSeconds = static_cast<int>((info.totalBytes - info.processedBytes) / speed);
                                    }
                                }

                                info.statusMessage = L"추출하는 중... " + std::to_wstring(pct) + L"% (" +
                                    PathHelper::FormatFileSize(info.processedBytes) + L" / " +
                                    PathHelper::FormatFileSize(info.totalBytes) + L")";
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
            if (waitRes == WAIT_OBJECT_0) break;
        }

        DWORD exitCode = 0;
        GetExitCodeProcess(pi.hProcess, &exitCode);
        CloseHandle(pi.hProcess);
        CloseHandle(pi.hThread);
        CloseHandle(hReadPipe);
        if (!listFilePath.empty()) DeleteFileW(listFilePath.c_str());

        if (canceled)
        {
            if (outErrorMessage) *outErrorMessage = L"사용자에 의해 작업이 취소되었습니다.";
            return false;
        }

        if (exitCode != 0 && exitCode != 1)
        {
            if (outErrorMessage)
            {
                *outErrorMessage = L"7-Zip 파일 추출 실패 (종료 코드: " + std::to_wstring(exitCode) + L")";
            }
            return false;
        }

        if (!stripPrefix.empty())
        {
            std::wstring normPrefix = PathHelper::Normalize(stripPrefix);
            while (!normPrefix.empty() && normPrefix.back() == L'\\') normPrefix.pop_back();

            if (!normPrefix.empty())
            {
                std::wstring prefixRoot = PathHelper::Combine(destDir, normPrefix);
                if (PathHelper::DirectoryExists(prefixRoot))
                {
                    std::wstring stagingDir = PathHelper::GetUniqueDirectoryPath(destDir, L"__ez_strip_tmp");
                    if (MoveFileW(prefixRoot.c_str(), stagingDir.c_str()))
                    {
                        std::wstring normDest = PathHelper::Normalize(destDir);
                        while (!normDest.empty() && normDest.back() == L'\\') normDest.pop_back();
                        std::wstring curParent = PathHelper::GetDirectory(prefixRoot);
                        while (!curParent.empty() && _wcsicmp(curParent.c_str(), normDest.c_str()) != 0)
                        {
                            if (!RemoveDirectoryW(curParent.c_str())) break;
                            curParent = PathHelper::GetDirectory(curParent);
                        }

                        WIN32_FIND_DATAW fd;
                        HANDLE hFind = FindFirstFileW(PathHelper::Combine(stagingDir, L"*").c_str(), &fd);
                        if (hFind != INVALID_HANDLE_VALUE)
                        {
                            do
                            {
                                if (wcscmp(fd.cFileName, L".") == 0 || wcscmp(fd.cFileName, L"..") == 0) continue;
                                std::wstring srcItem = PathHelper::Combine(stagingDir, fd.cFileName);
                                std::wstring dstItem = PathHelper::Combine(destDir, fd.cFileName);
                                MoveFileExW(srcItem.c_str(), dstItem.c_str(), MOVEFILE_REPLACE_EXISTING);
                            } while (FindNextFileW(hFind, &fd));
                            FindClose(hFind);
                        }
                        RemoveDirectoryW(stagingDir.c_str());
                    }
                }
            }
        }

        return true;
    }

    bool SevenZipEngine::TestArchive(
        const std::wstring& archivePath,
        ProgressCallback onProgress,
        CancelCallback isCanceled,
        std::wstring* outErrorMessage,
        HWND hWndOwner)
    {
        std::wstring exe7za = Get7zaPath();
        if (exe7za.empty())
        {
            if (outErrorMessage) *outErrorMessage = L"7-Zip 엔진(7za.exe)을 찾을 수 없습니다.";
            return false;
        }

        std::string stdoutStr;
        DWORD exitCode = 0;
        std::wstring cmd = L"\"" + exe7za + L"\" t -sccUTF-8 -p- -y -bd \"" + archivePath + L"\"";
        Execute7zaCapture(cmd, stdoutStr, exitCode, isCanceled);

        if (exitCode != 0 && exitCode != 1)
        {
            if (outErrorMessage) *outErrorMessage = L"아카이브 검증 오류가 발생했습니다.";
            return false;
        }

        return true;
    }
}
