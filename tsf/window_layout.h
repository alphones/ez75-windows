#ifndef EZTSF_WINDOW_LAYOUT_H
#define EZTSF_WINDOW_LAYOUT_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>

namespace ez75::tsf {

struct CaretPlacementInput {
    RECT caretPx{};
    RECT workAreaPx{};
    int winWidthPx = 0;
    int winHeightPx = 0;
    int gapPx = 4;
};

POINT computeCandidateWindowPos(const CaretPlacementInput &in);

UINT getDpiForPointOrWindow(POINT pt, HWND hwnd);

RECT getWorkAreaForRect(const RECT &rc);

HICON createModeTextIcon(wchar_t ch, int sizePx);

} // namespace ez75::tsf

#endif
