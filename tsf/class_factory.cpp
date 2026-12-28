#include "class_factory.h"

#include "dllmain.h"
#include "text_service.h"

#include <new>

namespace ez75::tsf {

EzClassFactory::EzClassFactory() { DllAddRef(); }
EzClassFactory::~EzClassFactory() { DllRelease(); }

STDMETHODIMP EzClassFactory::QueryInterface(REFIID riid, void **ppvObj) {
    if (ppvObj == nullptr) {
        return E_POINTER;
    }
    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) || IsEqualIID(riid, IID_IClassFactory)) {
        *ppvObj = static_cast<IClassFactory *>(this);
        AddRef();
        return S_OK;
    }

    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) EzClassFactory::AddRef() {
    return static_cast<ULONG>(++refCount_);
}

STDMETHODIMP_(ULONG) EzClassFactory::Release() {
    const LONG count = --refCount_;
    if (count == 0) {
        delete this;
    }
    return static_cast<ULONG>(count);
}

STDMETHODIMP EzClassFactory::CreateInstance(IUnknown *pUnkOuter, REFIID riid,
                                            void **ppvObj) {
    if (ppvObj == nullptr) {
        return E_POINTER;
    }
    *ppvObj = nullptr;

    if (pUnkOuter != nullptr) {
        return CLASS_E_NOAGGREGATION;
    }

    auto *service = new (std::nothrow) EzTextService();
    if (service == nullptr) {
        return E_OUTOFMEMORY;
    }

    const HRESULT hr = service->QueryInterface(riid, ppvObj);
    service->Release();
    return hr;
}

STDMETHODIMP EzClassFactory::LockServer(BOOL fLock) {
    if (fLock) {
        DllAddRef();
    } else {
        DllRelease();
    }
    return S_OK;
}

} // namespace ez75::tsf
