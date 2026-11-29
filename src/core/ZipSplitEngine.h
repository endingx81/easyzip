#pragma once

#include <windows.h>
#include <string>
#include <vector>
#include "ArchiveEngine.h"

namespace EasyZip
{
    class ZipSplitEngine
    {
    public:
        // Creates a standard PKZIP multi-volume spanned archive (.z01, .z02, ..., .zip)
        // Supports Zip64 for 4GB+ files and high-performance 4MB streaming.
        static bool CompressSpannedZip(
            const std::vector<std::wstring>& sourcePaths,
            const std::wstring& destArchive,
            int level,
            uint64_t splitSizeBytes,
            ProgressCallback onProgress,
            CancelCallback isCanceled,
            std::wstring* outErrorMessage);
    };
}
