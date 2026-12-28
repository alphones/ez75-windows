#include "window_layout.h"

#include <algorithm>
#include <cstdint>
#include <cstring>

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

namespace {

bool isTaskbarLightTheme() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return false; // default dark taskbar on Win10/11
    }
    DWORD val = 0;
    DWORD type = 0;
    DWORD size = sizeof(val);
    const LONG status = RegQueryValueExW(
        hKey, L"SystemUsesLightTheme", nullptr, &type,
        reinterpret_cast<LPBYTE>(&val), &size);
    RegCloseKey(hKey);
    if (status != ERROR_SUCCESS || type != REG_DWORD) {
        return false;
    }
    return val != 0;
}

} // namespace

HICON createModeTextIcon(wchar_t ch, int sizePx) {
    if (sizePx <= 0) {
        return nullptr;
    }

    const bool lightTaskbar = isTaskbarLightTheme();
    const uint32_t fgR = lightTaskbar ? 0x1Bu : 0xFFu;
    const uint32_t fgG = lightTaskbar ? 0x1Du : 0xFFu;
    const uint32_t fgB = lightTaskbar ? 0x21u : 0xFFu;

    BITMAPINFO bmi{};
    bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
    bmi.bmiHeader.biWidth = sizePx;
    bmi.bmiHeader.biHeight = -sizePx; // top-down DIB
    bmi.bmiHeader.biPlanes = 1;
    bmi.bmiHeader.biBitCount = 32;
    bmi.bmiHeader.biCompression = BI_RGB;

    void *bits = nullptr;
    HDC screenDc = GetDC(nullptr);
    HDC memDc = CreateCompatibleDC(screenDc);
    HBITMAP colorBmp =
        CreateDIBSection(memDc, &bmi, DIB_RGB_COLORS, &bits, nullptr, 0);
    ReleaseDC(nullptr, screenDc);

    if (memDc == nullptr || colorBmp == nullptr || bits == nullptr) {
        if (colorBmp != nullptr) {
            DeleteObject(colorBmp);
        }
        if (memDc != nullptr) {
            DeleteDC(memDc);
        }
        return nullptr;
    }

    const size_t pixelCount =
        static_cast<size_t>(sizePx) * static_cast<size_t>(sizePx);
    std::memset(bits, 0, pixelCount * 4);

    HGDIOBJ oldBmp = SelectObject(memDc, colorBmp);
    const int fontH = -MulDiv(sizePx, 82, 100);
    HFONT font = CreateFontW(fontH, 0, 0, 0, FW_SEMIBOLD, FALSE, FALSE, FALSE,
                             DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                             CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY,
                             DEFAULT_PITCH | FF_SWISS,
                             L"Microsoft JhengHei UI");
    HGDIOBJ oldFont = (font != nullptr) ? SelectObject(memDc, font) : nullptr;

    SetBkMode(memDc, TRANSPARENT);
    SetTextColor(memDc, RGB(255, 255, 255));
    RECT rc{0, 0, sizePx, sizePx};
    wchar_t text[2]{ch, L'\0'};
    DrawTextW(memDc, text, 1, &rc,
              DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX);
    GdiFlush();

    if (oldFont != nullptr) {
        SelectObject(memDc, oldFont);
    }
    if (font != nullptr) {
        DeleteObject(font);
    }
    SelectObject(memDc, oldBmp);
    DeleteDC(memDc);

    // Convert grayscale glyph intensity into premultiplied ARGB
    auto *px = static_cast<uint32_t *>(bits);
    for (size_t i = 0; i < pixelCount; ++i) {
        const uint32_t a = (px[i] >> 16) & 0xFFu;
        const uint32_t r = (fgR * a) / 255u;
        const uint32_t g = (fgG * a) / 255u;
        const uint32_t b = (fgB * a) / 255u;
        px[i] = (a << 24) | (r << 16) | (g << 8) | b;
    }

    HBITMAP maskBmp = CreateBitmap(sizePx, sizePx, 1, 1, nullptr);
    if (maskBmp == nullptr) {
        DeleteObject(colorBmp);
        return nullptr;
    }

    ICONINFO ii{};
    ii.fIcon = TRUE;
    ii.hbmMask = maskBmp;
    ii.hbmColor = colorBmp;
    HICON icon = CreateIconIndirect(&ii);

    DeleteObject(maskBmp);
    DeleteObject(colorBmp);
    return icon;
}

} // namespace ez75::tsf
