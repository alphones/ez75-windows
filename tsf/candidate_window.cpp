#include "candidate_window.h"

#include "utf_util.h"
#include "window_layout.h"

#include <dwmapi.h>
#include <windowsx.h>

#include <algorithm>
#include <cmath>
#include <string>

namespace ez75::tsf {

namespace {

constexpr wchar_t kClassName[] = L"Ez75CandidateWindowClass";
constexpr wchar_t kFontFamily[] = L"Microsoft JhengHei UI";

constexpr float kPadX = 8.0f;
constexpr float kPadY = 6.0f;
constexpr float kRowHeight = 28.0f;
constexpr float kRowGap = 2.0f;
constexpr float kIndexColWidth = 22.0f;
constexpr float kFooterHeight = 22.0f;
constexpr float kFooterGap = 4.0f;
constexpr float kMinWidthDip = 120.0f;
constexpr float kMaxWidthDip = 520.0f;
constexpr float kCornerRadius = 6.0f;
constexpr float kRowCornerRadius = 4.0f;
constexpr float kAccentBarWidth = 3.0f;

constexpr DWORD kDwmwaWindowCornerPreference = 33;
constexpr DWORD kDwmwcpRound = 2;

template <typename T>
void safeRelease(T *&ptr) {
    if (ptr != nullptr) {
        ptr->Release();
        ptr = nullptr;
    }
}

struct Palette {
    D2D1_COLOR_F bg;
    D2D1_COLOR_F border;
    D2D1_COLOR_F text;
    D2D1_COLOR_F indexText;
    D2D1_COLOR_F metaText;
    D2D1_COLOR_F selectedBg;
    D2D1_COLOR_F hoverBg;
    D2D1_COLOR_F accent;
    D2D1_COLOR_F divider;
};

Palette makePalette(bool light) {
    if (light) {
        return {
            D2D1::ColorF(0xFFFFFF, 1.0f),
            D2D1::ColorF(0xD6D8DC, 1.0f),
            D2D1::ColorF(0x1B1D21, 1.0f),
            D2D1::ColorF(0x6E7681, 1.0f),
            D2D1::ColorF(0x57606A, 1.0f),
            D2D1::ColorF(0xE8F1FD, 1.0f),
            D2D1::ColorF(0xF3F4F6, 1.0f),
            D2D1::ColorF(0x0067C0, 1.0f),
            D2D1::ColorF(0xE5E7EB, 1.0f),
        };
    }
    return {
        D2D1::ColorF(0x202225, 1.0f),
        D2D1::ColorF(0x3E4249, 1.0f),
        D2D1::ColorF(0xF3F4F6, 1.0f),
        D2D1::ColorF(0x9CA3AF, 1.0f),
        D2D1::ColorF(0xB0B6BF, 1.0f),
        D2D1::ColorF(0x2C3E56, 1.0f),
        D2D1::ColorF(0x2B2E33, 1.0f),
        D2D1::ColorF(0x4CA6FF, 1.0f),
        D2D1::ColorF(0x363A40, 1.0f),
    };
}

bool isSystemLightTheme() {
    HKEY hKey = nullptr;
    if (RegOpenKeyExW(
            HKEY_CURRENT_USER,
            L"Software\\Microsoft\\Windows\\CurrentVersion\\Themes\\Personalize",
            0, KEY_READ, &hKey) != ERROR_SUCCESS) {
        return true;
    }
    DWORD val = 1;
    DWORD type = 0;
    DWORD size = sizeof(val);
    const LONG status = RegQueryValueExW(
        hKey, L"AppsUseLightTheme", nullptr, &type,
        reinterpret_cast<LPBYTE>(&val), &size);
    RegCloseKey(hKey);
    if (status != ERROR_SUCCESS || type != REG_DWORD) {
        return true;
    }
    return val != 0;
}

float measureTextWidth(IDWriteFactory *factory, IDWriteTextFormat *format,
                       const std::wstring &text) {
    if (factory == nullptr || format == nullptr || text.empty()) {
        return 0.0f;
    }
    IDWriteTextLayout *layout = nullptr;
    if (FAILED(factory->CreateTextLayout(
            text.c_str(), static_cast<UINT32>(text.size()), format, 2000.0f,
            100.0f, &layout)) ||
        layout == nullptr) {
        return 0.0f;
    }
    DWRITE_TEXT_METRICS metrics{};
    float width = 0.0f;
    if (SUCCEEDED(layout->GetMetrics(&metrics))) {
        width = metrics.widthIncludingTrailingWhitespace;
    }
    layout->Release();
    return width;
}

wchar_t indexLabelChar(size_t idx) {
    return (idx < 9) ? static_cast<wchar_t>(L'1' + idx) : L'0';
}

} // namespace

CandidateWindow::~CandidateWindow() { destroy(); }

bool CandidateWindow::create(HINSTANCE hInst) {
    if (hwnd_ != nullptr) {
        return true;
    }

    WNDCLASSEXW wc{};
    if (!GetClassInfoExW(hInst, kClassName, &wc)) {
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = CandidateWindow::wndProc;
        wc.hInstance = hInst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.lpszClassName = kClassName;
        if (RegisterClassExW(&wc) == 0 &&
            GetLastError() != ERROR_CLASS_ALREADY_EXISTS) {
            return false;
        }
    }

    hwnd_ = CreateWindowExW(
        WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST, kClassName, L"",
        WS_POPUP, 0, 0, 120, 40, nullptr, nullptr, hInst, this);
    if (hwnd_ == nullptr) {
        return false;
    }

    // Apply Windows 11 rounded corners when supported (ignored on Win10)
    const DWORD pref = kDwmwcpRound;
    DwmSetWindowAttribute(hwnd_, kDwmwaWindowCornerPreference, &pref,
                          sizeof(pref));

    refreshTheme();
    ensureD2DFactories();
    return true;
}

void CandidateWindow::destroy() {
    hide();
    releaseResources();
    if (hwnd_ != nullptr) {
        DestroyWindow(hwnd_);
        hwnd_ = nullptr;
    }
    rowRects_.clear();
}

void CandidateWindow::setOnSelectCallback(
    std::function<void(size_t indexInPage)> cb) {
    onSelect_ = std::move(cb);
}

bool CandidateWindow::isVisible() const {
    return hwnd_ != nullptr && visible_ && IsWindowVisible(hwnd_);
}

void CandidateWindow::refreshTheme() { lightTheme_ = isSystemLightTheme(); }

bool CandidateWindow::ensureD2DFactories() {
    if (d2dFactory_ == nullptr) {
        if (FAILED(D2D1CreateFactory(D2D1_FACTORY_TYPE_SINGLE_THREADED,
                                     &d2dFactory_))) {
            return false;
        }
    }
    if (dwriteFactory_ == nullptr) {
        if (FAILED(DWriteCreateFactory(
                DWRITE_FACTORY_TYPE_SHARED, __uuidof(IDWriteFactory),
                reinterpret_cast<IUnknown **>(&dwriteFactory_)))) {
            return false;
        }
    }
    if (itemFormat_ == nullptr) {
        if (FAILED(dwriteFactory_->CreateTextFormat(
                kFontFamily, nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 15.0f,
                L"zh-TW", &itemFormat_))) {
            return false;
        }
        itemFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        itemFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    if (metaFormat_ == nullptr) {
        if (FAILED(dwriteFactory_->CreateTextFormat(
                kFontFamily, nullptr, DWRITE_FONT_WEIGHT_NORMAL,
                DWRITE_FONT_STYLE_NORMAL, DWRITE_FONT_STRETCH_NORMAL, 12.0f,
                L"zh-TW", &metaFormat_))) {
            return false;
        }
        metaFormat_->SetParagraphAlignment(DWRITE_PARAGRAPH_ALIGNMENT_CENTER);
        metaFormat_->SetWordWrapping(DWRITE_WORD_WRAPPING_NO_WRAP);
    }
    return true;
}

bool CandidateWindow::ensureRenderTarget() {
    if (hwnd_ == nullptr || !ensureD2DFactories()) {
        return false;
    }
    if (renderTarget_ != nullptr) {
        return true;
    }

    RECT rc{};
    GetClientRect(hwnd_, &rc);
    const UINT w = static_cast<UINT>((std::max)(1L, rc.right - rc.left));
    const UINT h = static_cast<UINT>((std::max)(1L, rc.bottom - rc.top));

    D2D1_RENDER_TARGET_PROPERTIES rtProps = D2D1::RenderTargetProperties();
    rtProps.dpiX = static_cast<float>(dpi_);
    rtProps.dpiY = static_cast<float>(dpi_);

    const HRESULT hr = d2dFactory_->CreateHwndRenderTarget(
        rtProps, D2D1::HwndRenderTargetProperties(hwnd_, D2D1::SizeU(w, h)),
        &renderTarget_);
    return SUCCEEDED(hr) && renderTarget_ != nullptr;
}

void CandidateWindow::discardRenderTarget() { safeRelease(renderTarget_); }

void CandidateWindow::releaseResources() {
    discardRenderTarget();
    safeRelease(metaFormat_);
    safeRelease(itemFormat_);
    safeRelease(dwriteFactory_);
    safeRelease(d2dFactory_);
}

void CandidateWindow::measureLayout(float &outWidthDip, float &outHeightDip) {
    ensureD2DFactories();

    if (ui_.compactHorizontalStrip && !ui_.pageItems.empty()) {
        constexpr float kPillPadX = 8.0f;
        constexpr float kPillGap = 4.0f;
        constexpr float kPillHeight = 26.0f;
        constexpr float kStripIdxW = 14.0f;

        float x = kPadX;
        rowRects_.clear();
        rowRects_.reserve(ui_.pageItems.size());
        for (size_t i = 0; i < ui_.pageItems.size(); ++i) {
            if (i > 0) {
                x += kPillGap;
            }
            const std::wstring wordW = utf8ToWide(ui_.pageItems[i].word);
            const float textW =
                measureTextWidth(dwriteFactory_, itemFormat_, wordW);
            const float pillW = kPillPadX * 2.0f + kStripIdxW + textW;
            rowRects_.push_back(
                D2D1::RectF(x, kPadY, x + pillW, kPadY + kPillHeight));
            x += pillW;
        }

        const bool hasFooter = !ui_.auxDownUtf8.empty();
        float footerW = 0.0f;
        if (hasFooter) {
            footerW = measureTextWidth(dwriteFactory_, metaFormat_,
                                       utf8ToWide(ui_.auxDownUtf8)) +
                      kPadX * 2.0f;
        }
        outWidthDip =
            std::clamp((std::max)(x + kPadX, footerW), kMinWidthDip, 640.0f);
        float y = kPadY + kPillHeight;
        if (hasFooter) {
            y += kFooterGap + 1.0f + kFooterGap + kFooterHeight;
        }
        outHeightDip = (std::max)(32.0f, y + kPadY);
        return;
    }

    float maxRowContent = 0.0f;
    for (const auto &item : ui_.pageItems) {
        const std::wstring wordW = utf8ToWide(item.word);
        const float w =
            kIndexColWidth + measureTextWidth(dwriteFactory_, itemFormat_, wordW);
        maxRowContent = (std::max)(maxRowContent, w);
    }

    const bool hasFooter =
        (ui_.totalPages > 1) || !ui_.auxDownUtf8.empty();
    float footerWidth = 0.0f;
    if (hasFooter) {
        const std::wstring hintW = utf8ToWide(ui_.auxDownUtf8);
        const float hintWpx =
            measureTextWidth(dwriteFactory_, metaFormat_, hintW);
        float pageWpx = 0.0f;
        if (ui_.totalPages > 1) {
            const std::wstring pageW =
                std::to_wstring(ui_.currentPage + 1) + L"/" +
                std::to_wstring(ui_.totalPages);
            pageWpx = measureTextWidth(dwriteFactory_, metaFormat_, pageW);
        }
        footerWidth = hintWpx + ((hintWpx > 0.0f && pageWpx > 0.0f) ? 16.0f : 0.0f) +
                      pageWpx;
    }

    const float desiredWidth =
        kPadX * 2.0f + (std::max)(maxRowContent, footerWidth) + 12.0f;
    outWidthDip = std::clamp(desiredWidth, kMinWidthDip, kMaxWidthDip);

    float y = kPadY;
    rowRects_.clear();
    rowRects_.reserve(ui_.pageItems.size());
    for (size_t i = 0; i < ui_.pageItems.size(); ++i) {
        if (i > 0) {
            y += kRowGap;
        }
        rowRects_.push_back(
            D2D1::RectF(kPadX, y, outWidthDip - kPadX, y + kRowHeight));
        y += kRowHeight;
    }

    if (hasFooter) {
        if (!ui_.pageItems.empty()) {
            y += kFooterGap + 1.0f + kFooterGap;
        }
        y += kFooterHeight;
    }
    y += kPadY;

    outHeightDip = (std::max)(32.0f, y);
}

void CandidateWindow::updateAndShow(const EzUiSnapshot &ui,
                                    const RECT &caretRectPx) {
    if (hwnd_ == nullptr) {
        return;
    }
    if (!ui.showCandidateWindow ||
        (ui.pageItems.empty() && ui.auxDownUtf8.empty())) {
        hide();
        return;
    }

    ui_ = ui;
    hoveredRow_ = -1;
    refreshTheme();

    const POINT anchor{caretRectPx.left, caretRectPx.bottom};
    dpi_ = getDpiForPointOrWindow(anchor, hwnd_);
    const float scale = static_cast<float>(dpi_) / 96.0f;

    measureLayout(contentWidthDip_, contentHeightDip_);
    const int winW =
        static_cast<int>(std::ceil(contentWidthDip_ * scale));
    const int winH =
        static_cast<int>(std::ceil(contentHeightDip_ * scale));

    CaretPlacementInput placement;
    placement.caretPx = caretRectPx;
    placement.workAreaPx = getWorkAreaForRect(caretRectPx);
    placement.winWidthPx = winW;
    placement.winHeightPx = winH;
    placement.gapPx = static_cast<int>(std::lround(4.0f * scale));
    const POINT pos = computeCandidateWindowPos(placement);

    SetWindowPos(hwnd_, HWND_TOPMOST, pos.x, pos.y, winW, winH,
                 SWP_NOACTIVATE | SWP_SHOWWINDOW);
    visible_ = true;

    if (renderTarget_ != nullptr) {
        renderTarget_->SetDpi(static_cast<float>(dpi_),
                              static_cast<float>(dpi_));
        renderTarget_->Resize(
            D2D1::SizeU(static_cast<UINT>(winW), static_cast<UINT>(winH)));
    }
    paint();
}

void CandidateWindow::hide() {
    if (hwnd_ != nullptr && visible_) {
        ShowWindow(hwnd_, SW_HIDE);
    }
    visible_ = false;
    hoveredRow_ = -1;
    rowRects_.clear();
}

void CandidateWindow::paint() {
    if (!ensureRenderTarget()) {
        return;
    }

    const Palette pal = makePalette(lightTheme_);
    renderTarget_->BeginDraw();
    renderTarget_->Clear(pal.bg);

    ID2D1SolidColorBrush *brush = nullptr;
    if (SUCCEEDED(renderTarget_->CreateSolidColorBrush(pal.text, &brush)) &&
        brush != nullptr) {
        if (ui_.compactHorizontalStrip && !ui_.pageItems.empty()) {
            // Draw horizontal pill strip
            for (size_t i = 0; i < ui_.pageItems.size() && i < rowRects_.size();
                 ++i) {
                const D2D1_RECT_F &rc = rowRects_[i];
                const bool isSelected = (i == ui_.cursorInPage);
                const bool isHovered = (static_cast<int>(i) == hoveredRow_);

                if (isSelected || isHovered) {
                    brush->SetColor(isSelected ? pal.selectedBg : pal.hoverBg);
                    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(
                        rc, kRowCornerRadius, kRowCornerRadius);
                    renderTarget_->FillRoundedRectangle(rr, brush);
                    if (isSelected) {
                        brush->SetColor(pal.accent);
                        const D2D1_ROUNDED_RECT bar = D2D1::RoundedRect(
                            D2D1::RectF(rc.left + 6.0f, rc.bottom - 2.5f,
                                        rc.right - 6.0f, rc.bottom - 0.5f),
                            1.0f, 1.0f);
                        renderTarget_->FillRoundedRectangle(bar, brush);
                    }
                }

                wchar_t idxBuf[2]{indexLabelChar(i), L'\0'};
                brush->SetColor(isSelected ? pal.accent : pal.indexText);
                const D2D1_RECT_F idxRc =
                    D2D1::RectF(rc.left + 8.0f, rc.top, rc.left + 22.0f,
                                rc.bottom);
                renderTarget_->DrawText(idxBuf, 1, metaFormat_, idxRc, brush);

                const std::wstring wordW = utf8ToWide(ui_.pageItems[i].word);
                brush->SetColor(pal.text);
                const D2D1_RECT_F wordRc =
                    D2D1::RectF(rc.left + 22.0f, rc.top, rc.right - 6.0f,
                                rc.bottom);
                renderTarget_->DrawText(wordW.c_str(),
                                        static_cast<UINT32>(wordW.size()),
                                        itemFormat_, wordRc, brush);
            }
        } else {
            // Draw candidate rows
            for (size_t i = 0; i < ui_.pageItems.size() && i < rowRects_.size();
                 ++i) {
                const D2D1_RECT_F &rc = rowRects_[i];
                const bool isSelected = (i == ui_.cursorInPage);
                const bool isHovered = (static_cast<int>(i) == hoveredRow_);

                if (isSelected || isHovered) {
                    brush->SetColor(isSelected ? pal.selectedBg : pal.hoverBg);
                    const D2D1_ROUNDED_RECT rr = D2D1::RoundedRect(
                        rc, kRowCornerRadius, kRowCornerRadius);
                    renderTarget_->FillRoundedRectangle(rr, brush);
                    if (isSelected) {
                        brush->SetColor(pal.accent);
                        const D2D1_ROUNDED_RECT bar = D2D1::RoundedRect(
                            D2D1::RectF(rc.left, rc.top + 5.0f,
                                        rc.left + kAccentBarWidth,
                                        rc.bottom - 5.0f),
                            1.5f, 1.5f);
                        renderTarget_->FillRoundedRectangle(bar, brush);
                    }
                }

                // Index label (1..9, 0)
                wchar_t idxBuf[2]{indexLabelChar(i), L'\0'};
                brush->SetColor(isSelected ? pal.accent : pal.indexText);
                const D2D1_RECT_F idxRc =
                    D2D1::RectF(rc.left + 8.0f, rc.top,
                                rc.left + 8.0f + kIndexColWidth, rc.bottom);
                renderTarget_->DrawText(idxBuf, 1, metaFormat_, idxRc, brush);

                // Candidate text
                const std::wstring wordW = utf8ToWide(ui_.pageItems[i].word);
                brush->SetColor(pal.text);
                const D2D1_RECT_F wordRc = D2D1::RectF(
                    rc.left + 8.0f + kIndexColWidth, rc.top, rc.right - 6.0f,
                    rc.bottom);
                renderTarget_->DrawText(wordW.c_str(),
                                        static_cast<UINT32>(wordW.size()),
                                        itemFormat_, wordRc, brush);
            }
        }

        // Footer (hint + page indicator)
        const bool hasFooter =
            (ui_.totalPages > 1) || !ui_.auxDownUtf8.empty();
        if (hasFooter) {
            float footerTop = kPadY;
            if (!rowRects_.empty()) {
                const float dividerY = rowRects_.back().bottom + kFooterGap;
                brush->SetColor(pal.divider);
                renderTarget_->DrawLine(
                    D2D1::Point2F(kPadX, dividerY),
                    D2D1::Point2F(contentWidthDip_ - kPadX, dividerY), brush,
                    1.0f);
                footerTop = dividerY + 1.0f + kFooterGap;
            }

            const float footerBottom = footerTop + kFooterHeight;
            brush->SetColor(pal.metaText);

            if (!ui_.auxDownUtf8.empty()) {
                const std::wstring hintW = utf8ToWide(ui_.auxDownUtf8);
                const D2D1_RECT_F hintRc = D2D1::RectF(
                    kPadX + 4.0f, footerTop,
                    contentWidthDip_ - kPadX - (ui_.totalPages > 1 ? 44.0f : 4.0f),
                    footerBottom);
                renderTarget_->DrawText(hintW.c_str(),
                                        static_cast<UINT32>(hintW.size()),
                                        metaFormat_, hintRc, brush,
                                        D2D1_DRAW_TEXT_OPTIONS_CLIP);
            }

            if (ui_.totalPages > 1) {
                const std::wstring pageW =
                    std::to_wstring(ui_.currentPage + 1) + L"/" +
                    std::to_wstring(ui_.totalPages);
                metaFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_TRAILING);
                const D2D1_RECT_F pageRc =
                    D2D1::RectF(kPadX + 4.0f, footerTop,
                                contentWidthDip_ - kPadX - 4.0f, footerBottom);
                renderTarget_->DrawText(pageW.c_str(),
                                        static_cast<UINT32>(pageW.size()),
                                        metaFormat_, pageRc, brush);
                metaFormat_->SetTextAlignment(DWRITE_TEXT_ALIGNMENT_LEADING);
            }
        }

        // Outer hairline border
        brush->SetColor(pal.border);
        const D2D1_ROUNDED_RECT borderRect = D2D1::RoundedRect(
            D2D1::RectF(0.5f, 0.5f, contentWidthDip_ - 0.5f,
                        contentHeightDip_ - 0.5f),
            kCornerRadius, kCornerRadius);
        renderTarget_->DrawRoundedRectangle(borderRect, brush, 1.0f);

        brush->Release();
    }

    const HRESULT hr = renderTarget_->EndDraw();
    if (hr == D2DERR_RECREATE_TARGET) {
        discardRenderTarget();
    }
}

LRESULT CALLBACK CandidateWindow::wndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                          LPARAM lParam) {
    CandidateWindow *self = nullptr;
    if (msg == WM_NCCREATE) {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        self = static_cast<CandidateWindow *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA,
                          reinterpret_cast<LONG_PTR>(self));
        if (self != nullptr) {
            self->hwnd_ = hwnd;
        }
    } else {
        self = reinterpret_cast<CandidateWindow *>(
            GetWindowLongPtrW(hwnd, GWLP_USERDATA));
    }

    if (self != nullptr) {
        return self->handleMessage(msg, wParam, lParam);
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

LRESULT CandidateWindow::handleMessage(UINT msg, WPARAM wParam, LPARAM lParam) {
    switch (msg) {
    case WM_MOUSEACTIVATE:
        return MA_NOACTIVATE;

    case WM_ERASEBKGND:
        return 1;

    case WM_PAINT: {
        PAINTSTRUCT ps{};
        BeginPaint(hwnd_, &ps);
        paint();
        EndPaint(hwnd_, &ps);
        return 0;
    }

    case WM_MOUSEMOVE: {
        if (!trackingMouse_) {
            TRACKMOUSEEVENT tme{};
            tme.cbSize = sizeof(tme);
            tme.dwFlags = TME_LEAVE;
            tme.hwndTrack = hwnd_;
            TrackMouseEvent(&tme);
            trackingMouse_ = true;
        }
        const float dipScale = 96.0f / static_cast<float>((std::max)(1u, dpi_));
        const float x = static_cast<float>(GET_X_LPARAM(lParam)) * dipScale;
        const float y = static_cast<float>(GET_Y_LPARAM(lParam)) * dipScale;
        int hit = -1;
        for (size_t i = 0; i < rowRects_.size(); ++i) {
            const auto &rc = rowRects_[i];
            if (x >= rc.left && x <= rc.right && y >= rc.top && y <= rc.bottom) {
                hit = static_cast<int>(i);
                break;
            }
        }
        if (hit != hoveredRow_) {
            hoveredRow_ = hit;
            paint();
        }
        return 0;
    }

    case WM_MOUSELEAVE:
        trackingMouse_ = false;
        if (hoveredRow_ != -1) {
            hoveredRow_ = -1;
            paint();
        }
        return 0;

    case WM_LBUTTONDOWN: {
        const float dipScale = 96.0f / static_cast<float>((std::max)(1u, dpi_));
        const float x = static_cast<float>(GET_X_LPARAM(lParam)) * dipScale;
        const float y = static_cast<float>(GET_Y_LPARAM(lParam)) * dipScale;
        for (size_t i = 0; i < rowRects_.size(); ++i) {
            const auto &rc = rowRects_[i];
            if (x >= rc.left && x <= rc.right && y >= rc.top && y <= rc.bottom) {
                if (onSelect_) {
                    onSelect_(i);
                }
                break;
            }
        }
        return 0;
    }

    default:
        break;
    }
    return DefWindowProcW(hwnd_, msg, wParam, lParam);
}

} // namespace ez75::tsf
