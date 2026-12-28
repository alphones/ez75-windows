#include "display_attribute.h"

#include "dllmain.h"
#include "guids.h"

#include <oleauto.h>

#include <new>

namespace ez75::tsf {

namespace {

TF_DISPLAYATTRIBUTE defaultInputDisplayAttribute() {
    TF_DISPLAYATTRIBUTE da{};
    da.crText.type = TF_CT_NONE;
    da.crBk.type = TF_CT_NONE;
    da.lsStyle = TF_LS_DOT;
    da.fBoldLine = FALSE;
    da.crLine.type = TF_CT_NONE;
    da.bAttr = TF_ATTR_INPUT;
    return da;
}

} // namespace

EzDisplayAttributeInfo::EzDisplayAttributeInfo()
    : attr_(defaultInputDisplayAttribute()) {
    DllAddRef();
}

EzDisplayAttributeInfo::~EzDisplayAttributeInfo() { DllRelease(); }

STDMETHODIMP EzDisplayAttributeInfo::QueryInterface(REFIID riid,
                                                    void **ppvObj) {
    if (ppvObj == nullptr) {
        return E_POINTER;
    }
    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfDisplayAttributeInfo)) {
        *ppvObj = static_cast<ITfDisplayAttributeInfo *>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) EzDisplayAttributeInfo::AddRef() {
    return static_cast<ULONG>(++refCount_);
}

STDMETHODIMP_(ULONG) EzDisplayAttributeInfo::Release() {
    const LONG count = --refCount_;
    if (count == 0) {
        delete this;
    }
    return static_cast<ULONG>(count);
}

STDMETHODIMP EzDisplayAttributeInfo::GetGUID(GUID *pguid) {
    if (pguid == nullptr) {
        return E_INVALIDARG;
    }
    *pguid = GUID_Ez75DisplayAttributeInput;
    return S_OK;
}

STDMETHODIMP EzDisplayAttributeInfo::GetDescription(BSTR *pbstrDesc) {
    if (pbstrDesc == nullptr) {
        return E_INVALIDARG;
    }
    *pbstrDesc = SysAllocString(L"Ez75 Input Composition");
    return (*pbstrDesc != nullptr) ? S_OK : E_OUTOFMEMORY;
}

STDMETHODIMP
EzDisplayAttributeInfo::GetAttributeInfo(TF_DISPLAYATTRIBUTE *pda) {
    if (pda == nullptr) {
        return E_INVALIDARG;
    }
    *pda = attr_;
    return S_OK;
}

STDMETHODIMP
EzDisplayAttributeInfo::SetAttributeInfo(const TF_DISPLAYATTRIBUTE *pda) {
    if (pda == nullptr) {
        return E_INVALIDARG;
    }
    attr_ = *pda;
    return S_OK;
}

STDMETHODIMP EzDisplayAttributeInfo::Reset() {
    attr_ = defaultInputDisplayAttribute();
    return S_OK;
}

EzEnumDisplayAttributeInfo::EzEnumDisplayAttributeInfo() { DllAddRef(); }
EzEnumDisplayAttributeInfo::~EzEnumDisplayAttributeInfo() { DllRelease(); }

STDMETHODIMP EzEnumDisplayAttributeInfo::QueryInterface(REFIID riid,
                                                        void **ppvObj) {
    if (ppvObj == nullptr) {
        return E_POINTER;
    }
    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_IEnumTfDisplayAttributeInfo)) {
        *ppvObj = static_cast<IEnumTfDisplayAttributeInfo *>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) EzEnumDisplayAttributeInfo::AddRef() {
    return static_cast<ULONG>(++refCount_);
}

STDMETHODIMP_(ULONG) EzEnumDisplayAttributeInfo::Release() {
    const LONG count = --refCount_;
    if (count == 0) {
        delete this;
    }
    return static_cast<ULONG>(count);
}

STDMETHODIMP
EzEnumDisplayAttributeInfo::Clone(IEnumTfDisplayAttributeInfo **ppEnum) {
    if (ppEnum == nullptr) {
        return E_INVALIDARG;
    }
    *ppEnum = nullptr;
    auto *clone = new (std::nothrow) EzEnumDisplayAttributeInfo();
    if (clone == nullptr) {
        return E_OUTOFMEMORY;
    }
    clone->index_ = index_;
    *ppEnum = clone;
    return S_OK;
}

STDMETHODIMP EzEnumDisplayAttributeInfo::Next(ULONG ulCount,
                                              ITfDisplayAttributeInfo **rgInfo,
                                              ULONG *pcFetched) {
    ULONG fetched = 0;
    if (ulCount == 0) {
        if (pcFetched != nullptr) {
            *pcFetched = 0;
        }
        return S_OK;
    }
    if (rgInfo == nullptr) {
        return E_INVALIDARG;
    }

    if (index_ == 0 && ulCount > 0) {
        auto *info = new (std::nothrow) EzDisplayAttributeInfo();
        if (info == nullptr) {
            return E_OUTOFMEMORY;
        }
        rgInfo[0] = info;
        ++index_;
        fetched = 1;
    }

    if (pcFetched != nullptr) {
        *pcFetched = fetched;
    }
    return (fetched == ulCount) ? S_OK : S_FALSE;
}

STDMETHODIMP EzEnumDisplayAttributeInfo::Reset() {
    index_ = 0;
    return S_OK;
}

STDMETHODIMP EzEnumDisplayAttributeInfo::Skip(ULONG ulCount) {
    if (index_ + ulCount >= 1) {
        index_ = 1;
        return (ulCount == 1 && index_ == 1) ? S_OK : S_FALSE;
    }
    index_ += ulCount;
    return S_OK;
}

} // namespace ez75::tsf
