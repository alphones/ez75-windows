#include "lang_bar.h"

#include "dllmain.h"
#include "guids.h"
#include "resource.h"
#include "window_layout.h"

#include <oleauto.h>
#include <olectl.h>

#include <algorithm>
#include <cstring>

namespace ez75::tsf {

namespace {
constexpr DWORD kLangBarSinkCookie = 1;
constexpr UINT kMenuIdToggleMode = 1;
constexpr UINT kMenuIdOpenSettings = 2;
constexpr wchar_t kServiceDesc[] = L"輕鬆輸入法2027";
} // namespace

EzLangBarButton::EzLangBarButton(std::function<bool()> isChineseFn,
                                 std::function<void()> onToggleFn,
                                 std::function<void()> onOpenSettingsFn)
    : isChineseFn_(std::move(isChineseFn)),
      onToggleFn_(std::move(onToggleFn)),
      onOpenSettingsFn_(std::move(onOpenSettingsFn)) {
    DllAddRef();
}

EzLangBarButton::~EzLangBarButton() {
    if (sink_ != nullptr) {
        sink_->Release();
        sink_ = nullptr;
    }
    DllRelease();
}

void EzLangBarButton::notifyUpdate() {
    if (sink_ != nullptr) {
        sink_->OnUpdate(TF_LBI_ICON | TF_LBI_TEXT | TF_LBI_TOOLTIP |
                        TF_LBI_STATUS);
    }
}

STDMETHODIMP EzLangBarButton::QueryInterface(REFIID riid, void **ppvObj) {
    if (ppvObj == nullptr) {
        return E_POINTER;
    }
    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfLangBarItem) ||
        IsEqualIID(riid, IID_ITfLangBarItemButton)) {
        *ppvObj = static_cast<ITfLangBarItemButton *>(this);
    } else if (IsEqualIID(riid, IID_ITfSource)) {
        *ppvObj = static_cast<ITfSource *>(this);
    }

    if (*ppvObj != nullptr) {
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) EzLangBarButton::AddRef() {
    return static_cast<ULONG>(++refCount_);
}

STDMETHODIMP_(ULONG) EzLangBarButton::Release() {
    const LONG count = --refCount_;
    if (count == 0) {
        delete this;
    }
    return static_cast<ULONG>(count);
}

STDMETHODIMP EzLangBarButton::GetInfo(TF_LANGBARITEMINFO *pInfo) {
    if (pInfo == nullptr) {
        return E_INVALIDARG;
    }
    pInfo->clsidService = CLSID_Ez75TextService;
    pInfo->guidItem = GUID_LBI_INPUTMODE;
    pInfo->dwStyle = TF_LBI_STYLE_BTN_BUTTON | TF_LBI_STYLE_SHOWNINTRAY;
    pInfo->ulSort = 0;
    wcscpy_s(pInfo->szDescription, ARRAYSIZE(pInfo->szDescription),
             kServiceDesc);
    return S_OK;
}

STDMETHODIMP EzLangBarButton::GetStatus(DWORD *pdwStatus) {
    if (pdwStatus == nullptr) {
        return E_INVALIDARG;
    }
    *pdwStatus = 0;
    return S_OK;
}

STDMETHODIMP EzLangBarButton::Show(BOOL fShow) {
    UNREFERENCED_PARAMETER(fShow);
    return E_NOTIMPL;
}

STDMETHODIMP EzLangBarButton::GetTooltipString(BSTR *pbstrToolTip) {
    if (pbstrToolTip == nullptr) {
        return E_INVALIDARG;
    }
    const bool zh = isChineseFn_ ? isChineseFn_() : true;
    *pbstrToolTip = SysAllocString(zh ? L"輕鬆輸入法2027（中文模式）"
                                      : L"輕鬆輸入法2027（英文模式）");
    return (*pbstrToolTip != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP EzLangBarButton::OnClick(TfLBIClick click, POINT pt,
                                      const RECT *prcArea) {
    UNREFERENCED_PARAMETER(pt);
    UNREFERENCED_PARAMETER(prcArea);
    if (click == TF_LBI_CLK_LEFT && onToggleFn_) {
        onToggleFn_();
    }
    return S_OK;
}

STDMETHODIMP EzLangBarButton::InitMenu(ITfMenu *pMenu) {
    if (pMenu == nullptr) {
        return E_INVALIDARG;
    }
    const wchar_t toggleLabel[] = L"切換中／英模式";
    HRESULT hr = pMenu->AddMenuItem(kMenuIdToggleMode, 0, nullptr, nullptr,
                                    toggleLabel,
                                    static_cast<ULONG>(wcslen(toggleLabel)),
                                    nullptr);
    if (SUCCEEDED(hr) && onOpenSettingsFn_) {
        const wchar_t settingsLabel[] = L"設定...";
        pMenu->AddMenuItem(kMenuIdOpenSettings, 0, nullptr, nullptr,
                           settingsLabel,
                           static_cast<ULONG>(wcslen(settingsLabel)), nullptr);
    }
    return hr;
}

STDMETHODIMP EzLangBarButton::OnMenuSelect(UINT wID) {
    if (wID == kMenuIdToggleMode && onToggleFn_) {
        onToggleFn_();
    } else if (wID == kMenuIdOpenSettings && onOpenSettingsFn_) {
        onOpenSettingsFn_();
    }
    return S_OK;
}

STDMETHODIMP EzLangBarButton::GetIcon(HICON *phIcon) {
    if (phIcon == nullptr) {
        return E_INVALIDARG;
    }
    const bool zh = isChineseFn_ ? isChineseFn_() : true;
    const int cx = GetSystemMetrics(SM_CXSMICON);
    const int cy = GetSystemMetrics(SM_CYSMICON);
    const int sizePx = (std::max)(16, (std::max)(cx, cy));
    HICON icon = createModeTextIcon(zh ? L'中' : L'英', sizePx);
    if (icon == nullptr) {
        icon = static_cast<HICON>(LoadImageW(
            g_hInst, MAKEINTRESOURCEW(IDI_EZ75_ICON), IMAGE_ICON, cx, cy,
            LR_DEFAULTCOLOR));
    }
    *phIcon = icon;
    return (*phIcon != nullptr) ? S_OK : E_FAIL;
}

STDMETHODIMP EzLangBarButton::GetText(BSTR *pbstrText) {
    if (pbstrText == nullptr) {
        return E_INVALIDARG;
    }
    const bool zh = isChineseFn_ ? isChineseFn_() : true;
    *pbstrText = SysAllocString(zh ? L"中" : L"英");
    return (*pbstrText != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP EzLangBarButton::AdviseSink(REFIID riid, IUnknown *punk,
                                         DWORD *pdwCookie) {
    if (punk == nullptr || pdwCookie == nullptr) {
        return E_INVALIDARG;
    }
    *pdwCookie = TF_INVALID_COOKIE;

    if (!IsEqualIID(riid, IID_ITfLangBarItemSink)) {
        return CONNECT_E_CANNOTCONNECT;
    }
    if (sink_ != nullptr) {
        return CONNECT_E_ADVISELIMIT;
    }
    const HRESULT hr = punk->QueryInterface(
        IID_ITfLangBarItemSink, reinterpret_cast<void **>(&sink_));
    if (FAILED(hr) || sink_ == nullptr) {
        sink_ = nullptr;
        return CONNECT_E_CANNOTCONNECT;
    }
    *pdwCookie = kLangBarSinkCookie;
    return S_OK;
}

STDMETHODIMP EzLangBarButton::UnadviseSink(DWORD dwCookie) {
    if (dwCookie != kLangBarSinkCookie || sink_ == nullptr) {
        return CONNECT_E_NOCONNECTION;
    }
    sink_->Release();
    sink_ = nullptr;
    return S_OK;
}

} // namespace ez75::tsf
