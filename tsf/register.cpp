#include "register.h"

#include "dllmain.h"
#include "guids.h"
#include "utf_util.h"

#include <msctf.h>
#include <objbase.h>
#include <olectl.h>

#include <array>
#include <string>

namespace {

constexpr LANGID kEz75LangId = MAKELANGID(LANG_CHINESE, SUBLANG_CHINESE_TRADITIONAL); // 0x0404
constexpr wchar_t kEz75DisplayName[] = L"輕鬆輸入法2027";
constexpr wchar_t kThreadingModel[] = L"Apartment";

std::wstring guidToStringW(REFGUID guid) {
    wchar_t buf[64]{};
    const int len = StringFromGUID2(guid, buf, 64);
    if (len <= 0) {
        return {};
    }
    return std::wstring(buf);
}

const std::array<const GUID *, 8> kRegisteredCategories = {
    &GUID_TFCAT_TIP_KEYBOARD,
    &GUID_TFCAT_TIPCAP_SECUREMODE,
    &GUID_TFCAT_TIPCAP_UIELEMENTENABLED,
    &GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT,
    &GUID_TFCAT_TIPCAP_COMLESS,
    &GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT,
    &GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT,
    &GUID_TFCAT_DISPLAYATTRIBUTEPROVIDER,
};

bool registerComServer(const std::wstring &dllPath) {
    const std::wstring clsidStr = guidToStringW(CLSID_Ez75TextService);
    if (clsidStr.empty()) {
        return false;
    }

    const std::wstring clsidKey = L"CLSID\\" + clsidStr;
    HKEY hKey = nullptr;
    if (RegCreateKeyExW(HKEY_CLASSES_ROOT, clsidKey.c_str(), 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }

    LONG status = RegSetValueExW(
        hKey, nullptr, 0, REG_SZ,
        reinterpret_cast<const BYTE *>(kEz75DisplayName),
        static_cast<DWORD>((wcslen(kEz75DisplayName) + 1) * sizeof(wchar_t)));
    RegCloseKey(hKey);
    if (status != ERROR_SUCCESS) {
        return false;
    }

    const std::wstring inprocKey = clsidKey + L"\\InprocServer32";
    if (RegCreateKeyExW(HKEY_CLASSES_ROOT, inprocKey.c_str(), 0, nullptr,
                        REG_OPTION_NON_VOLATILE, KEY_WRITE, nullptr, &hKey,
                        nullptr) != ERROR_SUCCESS) {
        return false;
    }

    status = RegSetValueExW(
        hKey, nullptr, 0, REG_SZ,
        reinterpret_cast<const BYTE *>(dllPath.c_str()),
        static_cast<DWORD>((dllPath.size() + 1) * sizeof(wchar_t)));
    if (status == ERROR_SUCCESS) {
        status = RegSetValueExW(
            hKey, L"ThreadingModel", 0, REG_SZ,
            reinterpret_cast<const BYTE *>(kThreadingModel),
            static_cast<DWORD>((wcslen(kThreadingModel) + 1) * sizeof(wchar_t)));
    }
    RegCloseKey(hKey);
    return status == ERROR_SUCCESS;
}

void unregisterComServer() {
    const std::wstring clsidStr = guidToStringW(CLSID_Ez75TextService);
    if (clsidStr.empty()) {
        return;
    }
    const std::wstring clsidKey = L"CLSID\\" + clsidStr;
    RegDeleteTreeW(HKEY_CLASSES_ROOT, clsidKey.c_str());
}

HRESULT registerProfile(const std::wstring &dllPath) {
    ITfInputProcessorProfileMgr *profileMgr = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfileMgr,
                                  reinterpret_cast<void **>(&profileMgr));
    if (FAILED(hr) || profileMgr == nullptr) {
        return FAILED(hr) ? hr : E_FAIL;
    }

    hr = profileMgr->RegisterProfile(
        CLSID_Ez75TextService, kEz75LangId, GUID_Ez75Profile,
        kEz75DisplayName, static_cast<ULONG>(wcslen(kEz75DisplayName)),
        dllPath.c_str(), static_cast<ULONG>(dllPath.size()), 0, nullptr, 0,
        TRUE, 0);
    profileMgr->Release();
    return hr;
}

HRESULT unregisterProfile() {
    ITfInputProcessorProfileMgr *profileMgr = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_InputProcessorProfiles, nullptr,
                                  CLSCTX_INPROC_SERVER,
                                  IID_ITfInputProcessorProfileMgr,
                                  reinterpret_cast<void **>(&profileMgr));
    if (FAILED(hr) || profileMgr == nullptr) {
        return FAILED(hr) ? hr : E_FAIL;
    }

    hr = profileMgr->UnregisterProfile(CLSID_Ez75TextService, kEz75LangId,
                                       GUID_Ez75Profile, 0);
    profileMgr->Release();
    return hr;
}

HRESULT registerCategories() {
    ITfCategoryMgr *catMgr = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr,
                                  CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                                  reinterpret_cast<void **>(&catMgr));
    if (FAILED(hr) || catMgr == nullptr) {
        return FAILED(hr) ? hr : E_FAIL;
    }

    for (const GUID *cat : kRegisteredCategories) {
        const HRESULT r =
            catMgr->RegisterCategory(CLSID_Ez75TextService, *cat,
                                     CLSID_Ez75TextService);
        if (FAILED(r)) {
            hr = r;
        }
    }
    catMgr->Release();
    return hr;
}

HRESULT unregisterCategories() {
    ITfCategoryMgr *catMgr = nullptr;
    HRESULT hr = CoCreateInstance(CLSID_TF_CategoryMgr, nullptr,
                                  CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                                  reinterpret_cast<void **>(&catMgr));
    if (FAILED(hr) || catMgr == nullptr) {
        return FAILED(hr) ? hr : E_FAIL;
    }

    for (const GUID *cat : kRegisteredCategories) {
        catMgr->UnregisterCategory(CLSID_Ez75TextService, *cat,
                                   CLSID_Ez75TextService);
    }
    catMgr->Release();
    return S_OK;
}

} // namespace

STDAPI DllRegisterServer() {
    const std::wstring dllPath = ez75::tsf::getModuleFilePath(g_hInst);
    if (dllPath.empty()) {
        return E_FAIL;
    }

    if (!registerComServer(dllPath)) {
        return SELFREG_E_CLASS;
    }

    const HRESULT coInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool needUninit = SUCCEEDED(coInit);

    HRESULT hr = registerProfile(dllPath);
    if (SUCCEEDED(hr)) {
        hr = registerCategories();
    }

    if (needUninit) {
        CoUninitialize();
    }
    return hr;
}

STDAPI DllUnregisterServer() {
    const HRESULT coInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    const bool needUninit = SUCCEEDED(coInit);

    unregisterCategories();
    unregisterProfile();

    if (needUninit) {
        CoUninitialize();
    }

    unregisterComServer();
    return S_OK;
}
