#ifndef EZTSF_LANG_BAR_H
#define EZTSF_LANG_BAR_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <ctfutb.h>
#include <msctf.h>

#include <atomic>
#include <functional>

namespace ez75::tsf {

class EzLangBarButton final : public ITfLangBarItemButton, public ITfSource {
public:
    EzLangBarButton(std::function<bool()> isChineseFn,
                    std::function<void()> onToggleFn,
                    std::function<void()> onOpenSettingsFn = {});
    ~EzLangBarButton();

    EzLangBarButton(const EzLangBarButton &) = delete;
    EzLangBarButton &operator=(const EzLangBarButton &) = delete;

    void notifyUpdate();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfLangBarItem
    STDMETHODIMP GetInfo(TF_LANGBARITEMINFO *pInfo) override;
    STDMETHODIMP GetStatus(DWORD *pdwStatus) override;
    STDMETHODIMP Show(BOOL fShow) override;
    STDMETHODIMP GetTooltipString(BSTR *pbstrToolTip) override;

    // ITfLangBarItemButton
    STDMETHODIMP OnClick(TfLBIClick click, POINT pt,
                         const RECT *prcArea) override;
    STDMETHODIMP InitMenu(ITfMenu *pMenu) override;
    STDMETHODIMP OnMenuSelect(UINT wID) override;
    STDMETHODIMP GetIcon(HICON *phIcon) override;
    STDMETHODIMP GetText(BSTR *pbstrText) override;

    // ITfSource
    STDMETHODIMP AdviseSink(REFIID riid, IUnknown *punk,
                            DWORD *pdwCookie) override;
    STDMETHODIMP UnadviseSink(DWORD dwCookie) override;

private:
    std::atomic<LONG> refCount_{1};
    std::function<bool()> isChineseFn_;
    std::function<void()> onToggleFn_;
    std::function<void()> onOpenSettingsFn_;
    ITfLangBarItemSink *sink_ = nullptr;
};

} // namespace ez75::tsf

#endif
