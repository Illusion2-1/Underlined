#pragma once

#include <memory>
#include <windows.h>
#include <ole2.h>

namespace WindowsSelection {
// Office applications can publish pictures alongside ordinary text. These
// handles have different size, duplication and destruction rules from HGLOBAL.
inline SIZE_T clipboardDataSize(UINT format, HANDLE data)
{
    if (!data)
        return 0;
    if (format == CF_ENHMETAFILE)
        return GetEnhMetaFileBits(static_cast<HENHMETAFILE>(data), 0, nullptr);
    if (format == CF_PALETTE) {
        WORD entries = 0;
        if (!GetObjectW(data, sizeof(entries), &entries) || !entries)
            return 0;
        return sizeof(LOGPALETTE) + (entries - 1) * sizeof(PALETTEENTRY);
    }
    const auto size = GlobalSize(data);
    if (format != CF_METAFILEPICT)
        return size;
    // A METAFILEPICT block owns a second handle for the drawing itself.
    if (size < sizeof(METAFILEPICT))
        return 0;
    const auto *picture = static_cast<const METAFILEPICT *>(GlobalLock(data));
    if (!picture)
        return 0;
    const auto bytes = GetMetaFileBitsEx(picture->hMF, 0, nullptr);
    GlobalUnlock(data);
    return bytes ? size + bytes : 0;
}

struct ReleaseClipboardData {
    UINT format;
    void operator()(HANDLE data) const
    {
        if (format == CF_ENHMETAFILE) {
            DeleteEnhMetaFile(static_cast<HENHMETAFILE>(data));
        } else if (format == CF_PALETTE) {
            DeleteObject(data);
        } else if (format == CF_METAFILEPICT) {
            STGMEDIUM medium{};
            medium.tymed = TYMED_MFPICT;
            medium.hMetaFilePict = static_cast<HMETAFILEPICT>(data);
            ReleaseStgMedium(&medium);
        } else {
            GlobalFree(data);
        }
    }
};

using ClipboardData = std::unique_ptr<void, ReleaseClipboardData>;

inline ClipboardData duplicateClipboardData(UINT format, HANDLE data)
{
    // OleDuplicateData handles classic metafiles and palettes, but not EMF.
    HANDLE copy = format == CF_ENHMETAFILE
        ? CopyEnhMetaFileW(static_cast<HENHMETAFILE>(data), nullptr)
        : OleDuplicateData(data, CLIPFORMAT(format), GMEM_MOVEABLE);
    return ClipboardData(copy, ReleaseClipboardData{format});
}
}
