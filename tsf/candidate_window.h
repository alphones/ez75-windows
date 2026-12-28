#ifndef EZTSF_CANDIDATE_WINDOW_H
#define EZTSF_CANDIDATE_WINDOW_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <d2d1.h>
#include <dwrite.h>

#include "ezengine_core.h"

#include <functional>
#include <vector>

namespace ez75::tsf {

class CandidateWindow {
public:
    CandidateWindow() = default;
    ~CandidateWindow();

    CandidateWindow(const CandidateWindow &) = delete;
    CandidateWindow &operator=(const CandidateWindow &) = delete;

    bool create(HINSTANCE hInst);
    void destroy();

    void setOnSelectCallback(std::function<void(size_t indexInPage)> cb);
    void updateAndShow(const EzUiSnapshot &ui, const RECT &caretRectPx);
    void hide();

    bool isVisible() const;
    HWND hwnd() const { return hwnd_; }

private:
    static LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam,
                                    LPARAM lParam);
    LRESULT handleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

    bool ensureD2DFactories();
    bool ensureRenderTarget();
    void discardRenderTarget();
    void releaseResources();

    void refreshTheme();
    void measureLayout(float &outWidthDip, float &outHeightDip);
    void paint();

    HWND hwnd_ = nullptr;
    UINT dpi_ = 96;
    bool lightTheme_ = true;
    bool visible_ = false;
    bool trackingMouse_ = false;
    int hoveredRow_ = -1;

    EzUiSnapshot ui_;
    std::vector<D2D1_RECT_F> rowRects_;
    float contentWidthDip_ = 160.0f;
    float contentHeightDip_ = 40.0f;

    std::function<void(size_t)> onSelect_;

    ID2D1Factory *d2dFactory_ = nullptr;
    IDWriteFactory *dwriteFactory_ = nullptr;
    IDWriteTextFormat *itemFormat_ = nullptr;
    IDWriteTextFormat *metaFormat_ = nullptr;
    ID2D1HwndRenderTarget *renderTarget_ = nullptr;
};

} // namespace ez75::tsf

#endif
