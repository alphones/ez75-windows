#include "dllmain.h"

#include "class_factory.h"
#include "guids.h"

#include <atomic>
#include <new>

HINSTANCE g_hInst = nullptr;

namespace {
std::atomic<LONG> g_dllRefCount{0};
}

LONG DllAddRef() { return ++g_dllRefCount; }
LONG DllRelease() { return --g_dllRefCount; }
LONG DllGetRefCount() { return g_dllRefCount.load(); }

BOOL APIENTRY DllMain(HINSTANCE hInstance, DWORD dwReason, LPVOID lpReserved) {
    UNREFERENCED_PARAMETER(lpReserved);
    if (dwReason == DLL_PROCESS_ATTACH) {
        g_hInst = hInstance;
        DisableThreadLibraryCalls(hInstance);
    }
    return TRUE;
}

STDAPI DllCanUnloadNow() { return (g_dllRefCount.load() <= 0) ? S_OK : S_FALSE; }

STDAPI DllGetClassObject(REFCLSID rclsid, REFIID riid, LPVOID *ppvObj) {
    if (ppvObj == nullptr) {
        return E_POINTER;
    }
    *ppvObj = nullptr;

    if (!IsEqualCLSID(rclsid, CLSID_Ez75TextService)) {
        return CLASS_E_CLASSNOTAVAILABLE;
    }

    auto *factory = new (std::nothrow) ez75::tsf::EzClassFactory();
    if (factory == nullptr) {
        return E_OUTOFMEMORY;
    }

    const HRESULT hr = factory->QueryInterface(riid, ppvObj);
    factory->Release();
    return hr;
}
