#ifndef EZTSF_DISPLAY_ATTRIBUTE_H
#define EZTSF_DISPLAY_ATTRIBUTE_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <msctf.h>

#include <atomic>

namespace ez75::tsf {

enum class DisplayAttrKind { Input, Converted, Target };

class EzDisplayAttributeInfo final : public ITfDisplayAttributeInfo {
public:
    explicit EzDisplayAttributeInfo(DisplayAttrKind kind = DisplayAttrKind::Input);
    ~EzDisplayAttributeInfo();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfDisplayAttributeInfo
    STDMETHODIMP GetGUID(GUID *pguid) override;
    STDMETHODIMP GetDescription(BSTR *pbstrDesc) override;
    STDMETHODIMP GetAttributeInfo(TF_DISPLAYATTRIBUTE *pda) override;
    STDMETHODIMP SetAttributeInfo(const TF_DISPLAYATTRIBUTE *pda) override;
    STDMETHODIMP Reset() override;

private:
    std::atomic<LONG> refCount_{1};
    DisplayAttrKind kind_ = DisplayAttrKind::Input;
    TF_DISPLAYATTRIBUTE attr_{};
};

class EzEnumDisplayAttributeInfo final : public IEnumTfDisplayAttributeInfo {
public:
    EzEnumDisplayAttributeInfo();
    ~EzEnumDisplayAttributeInfo();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // IEnumTfDisplayAttributeInfo
    STDMETHODIMP Clone(IEnumTfDisplayAttributeInfo **ppEnum) override;
    STDMETHODIMP Next(ULONG ulCount, ITfDisplayAttributeInfo **rgInfo,
                      ULONG *pcFetched) override;
    STDMETHODIMP Reset() override;
    STDMETHODIMP Skip(ULONG ulCount) override;

private:
    std::atomic<LONG> refCount_{1};
    ULONG index_ = 0;
};

} // namespace ez75::tsf

#endif
