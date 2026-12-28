#include "window_layout.h"

#include <algorithm>

namespace ez75::tsf {

POINT computeCandidateWindowPos(const CaretPlacementInput &in) {
    const int minX = in.workAreaPx.left;
    const int maxX = (std::max)(in.workAreaPx.left,
                                in.workAreaPx.right - in.winWidthPx);
    const int minY = in.workAreaPx.top;
    const int maxY = (std::max)(in.workAreaPx.top,
                                in.workAreaPx.bottom - in.winHeightPx);

    // Default: directly below caret
    int x = in.caretPx.left;
    int y = in.caretPx.bottom + in.gapPx;

    // Flip above caret if bottom edge overflows monitor work area
    if (y + in.winHeightPx > in.workAreaPx.bottom) {
        y = in.caretPx.top - in.gapPx - in.winHeightPx;
    }

    // Clamp horizontally (shift left on right-edge overflow) and vertically
    if (x + in.winWidthPx > in.workAreaPx.right) {
        x = in.workAreaPx.right - in.winWidthPx;
    }
    x = std::clamp(x, minX, maxX);
    y = std::clamp(y, minY, maxY);

    return POINT{x, y};
}

UINT getDpiForPointOrWindow(POINT pt, HWND hwnd) {
    using FnGetDpiForMonitor =
        HRESULT(WINAPI *)(HMONITOR, int, UINT *, UINT *);
    static FnGetDpiForMonitor pGetDpiForMonitor = []() -> FnGetDpiForMonitor {
        HMODULE shcore = LoadLibraryW(L"shcore.dll");
        if (shcore == nullptr) {
            return nullptr;
        }
        return reinterpret_cast<FnGetDpiForMonitor>(
            GetProcAddress(shcore, "GetDpiForMonitor"));
    }();

    if (pGetDpiForMonitor != nullptr) {
        HMONITOR mon = MonitorFromPoint(pt, MONITOR_DEFAULTTONEAREST);
        UINT dpiX = 96;
        UINT dpiY = 96;
        // MDT_EFFECTIVE_DPI == 0
        if (mon != nullptr && SUCCEEDED(pGetDpiForMonitor(mon, 0, &dpiX, &dpiY)) &&
            dpiX > 0) {
            return dpiX;
        }
    }

    using FnGetDpiForWindow = UINT(WINAPI *)(HWND);
    static FnGetDpiForWindow pGetDpiForWindow = []() -> FnGetDpiForWindow {
        HMODULE user32 = GetModuleHandleW(L"user32.dll");
        if (user32 == nullptr) {
            return nullptr;
        }
        return reinterpret_cast<FnGetDpiForWindow>(
            GetProcAddress(user32, "GetDpiForWindow"));
    }();

    if (hwnd != nullptr && pGetDpiForWindow != nullptr) {
        const UINT dpi = pGetDpiForWindow(hwnd);
        if (dpi > 0) {
            return dpi;
        }
    }

    return 96;
}

RECT getWorkAreaForRect(const RECT &rc) {
    HMONITOR mon = MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST);
    MONITORINFO mi{};
    mi.cbSize = sizeof(mi);
    if (mon != nullptr && GetMonitorInfoW(mon, &mi)) {
        return mi.rcWork;
    }
    RECT fallback{};
    SystemParametersInfoW(SPI_GETWORKAREA, 0, &fallback, 0);
    return fallback;
}

} // namespace ez75::tsf
