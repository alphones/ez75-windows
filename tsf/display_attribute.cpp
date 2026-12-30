#include "display_attribute.h"

#include "dllmain.h"
#include "guids.h"

#include <oleauto.h>

#include <new>

namespace ez75::tsf {

namespace {

constexpr ULONG kAttrCount = 3;

DisplayAttrKind kindFromIndex(ULONG idx) {
    switch (idx) {
    case 1:
        return DisplayAttrKind::Converted;
    case 2:
        return DisplayAttrKind::Target;
    case 0:
    default:
        return DisplayAttrKind::Input;
    }
}

TF_DISPLAYATTRIBUTE defaultDisplayAttribute(DisplayAttrKind kind) {
    TF_DISPLAYATTRIBUTE da{};
    da.crText.type = TF_CT_NONE;
    da.crBk.type = TF_CT_NONE;
    da.crLine.type = TF_CT_NONE;
    switch (kind) {
    case DisplayAttrKind::Converted:
        da.lsStyle = TF_LS_DOT;
        da.fBoldLine = FALSE;
        da.bAttr = TF_ATTR_CONVERTED;
        break;
    case DisplayAttrKind::Target:
        da.lsStyle = TF_LS_SOLID;
        da.fBoldLine = TRUE;
        da.bAttr = TF_ATTR_TARGET_CONVERTED;
        break;
    case DisplayAttrKind::Input:
    default:
        da.lsStyle = TF_LS_DOT;
        da.fBoldLine = FALSE;
        da.bAttr = TF_ATTR_INPUT;
        break;
    }
    return da;
}

} // namespace

EzDisplayAttributeInfo::EzDisplayAttributeInfo(DisplayAttrKind kind)
    : kind_(kind), attr_(defaultDisplayAttribute(kind)) {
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
    switch (kind_) {
    case DisplayAttrKind::Converted:
        *pguid = GUID_Ez75DisplayAttributeConverted;
        break;
    case DisplayAttrKind::Target:
        *pguid = GUID_Ez75DisplayAttributeTarget;
        break;
    case DisplayAttrKind::Input:
    default:
        *pguid = GUID_Ez75DisplayAttributeInput;
        break;
    }
    return S_OK;
}

STDMETHODIMP EzDisplayAttributeInfo::GetDescription(BSTR *pbstrDesc) {
    if (pbstrDesc == nullptr) {
        return E_INVALIDARG;
    }
    const wchar_t *desc = L"Ez75 Input Composition";
    if (kind_ == DisplayAttrKind::Converted) {
        desc = L"Ez75 Converted Segment";
    } else if (kind_ == DisplayAttrKind::Target) {
        desc = L"Ez75 Target Segment";
    }
    *pbstrDesc = SysAllocString(desc);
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
    attr_ = defaultDisplayAttribute(kind_);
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

    while (fetched < ulCount && index_ < kAttrCount) {
        auto *info =
            new (std::nothrow) EzDisplayAttributeInfo(kindFromIndex(index_));
        if (info == nullptr) {
            for (ULONG i = 0; i < fetched; ++i) {
                rgInfo[i]->Release();
                rgInfo[i] = nullptr;
            }
            if (pcFetched != nullptr) {
                *pcFetched = 0;
            }
            return E_OUTOFMEMORY;
        }
        rgInfo[fetched++] = info;
        ++index_;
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
    if (index_ + ulCount >= kAttrCount) {
        const bool exact = (index_ + ulCount == kAttrCount);
        index_ = kAttrCount;
        return exact ? S_OK : S_FALSE;
    }
    index_ += ulCount;
    return S_OK;
}

} // namespace ez75::tsf
