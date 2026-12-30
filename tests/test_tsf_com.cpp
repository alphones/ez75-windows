#include "guids.h"
#include "key_translator.h"

#include <msctf.h>
#include <objbase.h>

#include <cassert>
#include <cstring>
#include <iostream>
#include <string>

using ez75::EzKeyEvent;
using ez75::tsf::isPureModifierVk;
using ez75::tsf::LeftShiftOnlyTracker;
using ez75::tsf::ShiftTapDetector;
using ez75::tsf::translateWinKeyToEzKeyEvent;

namespace {

void testKeyTranslation() {
    BYTE state[256]{};
    const HKL hkl = GetKeyboardLayout(0);

    // Special keys
    assert(translateWinKeyToEzKeyEvent(VK_SPACE, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::Space);
    assert(translateWinKeyToEzKeyEvent(VK_RETURN, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::Enter);
    assert(translateWinKeyToEzKeyEvent(VK_BACK, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::BackSpace);
    assert(translateWinKeyToEzKeyEvent(VK_ESCAPE, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::Escape);
    assert(translateWinKeyToEzKeyEvent(VK_TAB, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::Tab);
    assert(translateWinKeyToEzKeyEvent(VK_LEFT, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::Left);
    assert(translateWinKeyToEzKeyEvent(VK_RIGHT, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::Right);
    assert(translateWinKeyToEzKeyEvent(VK_UP, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::Up);
    assert(translateWinKeyToEzKeyEvent(VK_DOWN, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::Down);
    assert(translateWinKeyToEzKeyEvent(VK_PRIOR, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::PageUp);
    assert(translateWinKeyToEzKeyEvent(VK_NEXT, 0, state, hkl).special ==
           EzKeyEvent::SpecialKey::PageDown);

    // Numpad 0..9
    for (int d = 0; d <= 9; ++d) {
        auto ev = translateWinKeyToEzKeyEvent(VK_NUMPAD0 + d, 0, state, hkl);
        assert(ev.numpadDigit == d);
        assert(ev.unicode == 0);
    }

    // Pure modifiers
    assert(isPureModifierVk(VK_SHIFT));
    assert(isPureModifierVk(VK_LCONTROL));
    assert(isPureModifierVk(VK_RMENU));
    assert(!isPureModifierVk('A'));

    // Ctrl+C flag
    state[VK_CONTROL] = 0x80;
    auto ctrlC = translateWinKeyToEzKeyEvent('C', 0, state, hkl);
    assert(ctrlC.ctrl && !ctrlC.alt && !ctrlC.win);
    std::memset(state, 0, sizeof(state));

    // Alt+2 resolves digit '2' while preserving alt=true
    state[VK_MENU] = 0x80;
    auto alt2 = translateWinKeyToEzKeyEvent('2', 0, state, hkl);
    assert(alt2.alt && !alt2.ctrl && !alt2.win);
    assert(alt2.unicode == '2');
    std::memset(state, 0, sizeof(state));

    // WM_SYSKEYDOWN Alt context bit (lParam bit 29) sets alt=true even if VK_MENU is unset
    auto alt2Ctx = translateWinKeyToEzKeyEvent('2', 1L << 29, state, hkl);
    assert(alt2Ctx.alt && !alt2Ctx.ctrl && !alt2Ctx.win);
    assert(alt2Ctx.unicode == '2');

    // All 10 Alt+digit preserved-key GUIDs must be distinct and non-null
    const GUID altGuids[10] = {
        GUID_Ez75PreservedKeyAlt0, GUID_Ez75PreservedKeyAlt1,
        GUID_Ez75PreservedKeyAlt2, GUID_Ez75PreservedKeyAlt3,
        GUID_Ez75PreservedKeyAlt4, GUID_Ez75PreservedKeyAlt5,
        GUID_Ez75PreservedKeyAlt6, GUID_Ez75PreservedKeyAlt7,
        GUID_Ez75PreservedKeyAlt8, GUID_Ez75PreservedKeyAlt9,
    };
    for (int i = 0; i < 10; ++i) {
        assert(!IsEqualGUID(altGuids[i], GUID_NULL));
        for (int j = i + 1; j < 10; ++j) {
            assert(!IsEqualGUID(altGuids[i], altGuids[j]));
        }
    }

    // Ctrl+, / Ctrl+. / Ctrl+; / Ctrl+' resolve punctuation while preserving ctrl=true
    state[VK_CONTROL] = 0x80;
    auto ctrlComma = translateWinKeyToEzKeyEvent(VK_OEM_COMMA, 0, state, hkl);
    assert(ctrlComma.ctrl && !ctrlComma.alt && ctrlComma.unicode == ',');
    auto ctrlDot = translateWinKeyToEzKeyEvent(VK_OEM_PERIOD, 0, state, hkl);
    assert(ctrlDot.ctrl && !ctrlDot.alt && ctrlDot.unicode == '.');
    auto ctrlSemi = translateWinKeyToEzKeyEvent(VK_OEM_1, 0, state, hkl);
    assert(ctrlSemi.ctrl && !ctrlSemi.alt && ctrlSemi.unicode == ';');
    auto ctrlApos = translateWinKeyToEzKeyEvent(VK_OEM_7, 0, state, hkl);
    assert(ctrlApos.ctrl && !ctrlApos.alt && ctrlApos.unicode == '\'');
    std::memset(state, 0, sizeof(state));

    // ShiftTapDetector
    ShiftTapDetector detector;
    detector.onKeyDown(VK_LSHIFT);
    assert(detector.onKeyUp(VK_LSHIFT));

    detector.onKeyDown(VK_SHIFT);
    detector.onKeyDown('A');
    assert(!detector.onKeyUp(VK_SHIFT));

    // LeftShiftOnlyTracker (matches SampleIME TF_MOD_ON_KEYUP pattern)
    LeftShiftOnlyTracker ls;
    const LPARAM lShiftDown = (0x2A << 16);
    const LPARAM lShiftRepeat = (0x2A << 16) | 0x40000000;
    const LPARAM rShiftDown = (0x36 << 16);

    // Clean Left Shift tap
    ls.onKeyDown(VK_SHIFT, lShiftDown, false, false);
    assert(ls.consumeIfLeftShiftOnly());
    assert(!ls.consumeIfLeftShiftOnly()); // cleared after consume

    // Held Left Shift with repeat stays true
    ls.onKeyDown(VK_SHIFT, lShiftDown, false, false);
    ls.onKeyDown(VK_SHIFT, lShiftRepeat, false, false);
    assert(ls.consumeIfLeftShiftOnly());

    // Right Shift rejected
    ls.onKeyDown(VK_SHIFT, rShiftDown, false, false);
    assert(!ls.consumeIfLeftShiftOnly());

    // Left Shift + 'G' rejected
    ls.onKeyDown(VK_SHIFT, lShiftDown, false, false);
    ls.onKeyDown('G', 0, false, false);
    assert(!ls.consumeIfLeftShiftOnly());

    // Ctrl+LeftShift and Alt+LeftShift rejected
    ls.onKeyDown(VK_SHIFT, lShiftDown, true, false);
    assert(!ls.consumeIfLeftShiftOnly());
    ls.onKeyDown(VK_SHIFT, lShiftDown, false, true);
    assert(!ls.consumeIfLeftShiftOnly());
}

void testComServerLifecycle(const wchar_t *dllPath) {
    const HRESULT coInit = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    assert(SUCCEEDED(coInit));

    HMODULE hMod = LoadLibraryW(dllPath);
    assert(hMod != nullptr);

    using FnDllGetClassObject = HRESULT(STDAPICALLTYPE *)(REFCLSID, REFIID, LPVOID *);
    using FnDllCanUnloadNow = HRESULT(STDAPICALLTYPE *)();
    using FnDllRegister = HRESULT(STDAPICALLTYPE *)();

    auto pGetClassObject = reinterpret_cast<FnDllGetClassObject>(
        GetProcAddress(hMod, "DllGetClassObject"));
    auto pCanUnloadNow = reinterpret_cast<FnDllCanUnloadNow>(
        GetProcAddress(hMod, "DllCanUnloadNow"));
    auto pRegisterServer = reinterpret_cast<FnDllRegister>(
        GetProcAddress(hMod, "DllRegisterServer"));
    auto pUnregisterServer = reinterpret_cast<FnDllRegister>(
        GetProcAddress(hMod, "DllUnregisterServer"));

    assert(pGetClassObject != nullptr);
    assert(pCanUnloadNow != nullptr);
    assert(pRegisterServer != nullptr);
    assert(pUnregisterServer != nullptr);

    assert(pCanUnloadNow() == S_OK);

    IClassFactory *factory = nullptr;
    assert(SUCCEEDED(pGetClassObject(CLSID_Ez75TextService, IID_IClassFactory,
                                     reinterpret_cast<void **>(&factory))));
    assert(factory != nullptr);
    assert(pCanUnloadNow() == S_FALSE);

    ITfTextInputProcessorEx *tipEx = nullptr;
    assert(SUCCEEDED(factory->CreateInstance(
        nullptr, IID_ITfTextInputProcessorEx,
        reinterpret_cast<void **>(&tipEx))));
    assert(tipEx != nullptr);

    auto assertQI = [tipEx](REFIID iid) {
        IUnknown *punk = nullptr;
        const HRESULT hr =
            tipEx->QueryInterface(iid, reinterpret_cast<void **>(&punk));
        assert(SUCCEEDED(hr) && punk != nullptr);
        punk->Release();
    };

    assertQI(IID_ITfTextInputProcessor);
    assertQI(IID_ITfTextInputProcessorEx);
    assertQI(IID_ITfKeyEventSink);
    assertQI(IID_ITfThreadMgrEventSink);
    assertQI(IID_ITfCompositionSink);
    assertQI(IID_ITfDisplayAttributeProvider);

    // Verify all 3 display attributes (Input, Converted, Target) are exposed
    {
        ITfDisplayAttributeProvider *dap = nullptr;
        assert(SUCCEEDED(tipEx->QueryInterface(
            IID_ITfDisplayAttributeProvider,
            reinterpret_cast<void **>(&dap))) &&
               dap != nullptr);
        IEnumTfDisplayAttributeInfo *en = nullptr;
        assert(SUCCEEDED(dap->EnumDisplayAttributeInfo(&en)) && en != nullptr);
        ITfDisplayAttributeInfo *infos[4]{};
        ULONG fetched = 0;
        const HRESULT hrNext = en->Next(4, infos, &fetched);
        assert(hrNext == S_FALSE && fetched == 3);
        GUID guids[3]{};
        for (ULONG i = 0; i < fetched; ++i) {
            assert(SUCCEEDED(infos[i]->GetGUID(&guids[i])));
            infos[i]->Release();
        }
        assert(IsEqualGUID(guids[0], GUID_Ez75DisplayAttributeInput));
        assert(IsEqualGUID(guids[1], GUID_Ez75DisplayAttributeConverted));
        assert(IsEqualGUID(guids[2], GUID_Ez75DisplayAttributeTarget));
        en->Release();
        dap->Release();
    }

    // Unknown IID must fail cleanly with E_NOINTERFACE
    {
        IUnknown *punk = nullptr;
        const HRESULT hr = tipEx->QueryInterface(
            GUID_Ez75LangBarItem, reinterpret_cast<void **>(&punk));
        assert(hr == E_NOINTERFACE && punk == nullptr);
    }

    tipEx->Release();
    factory->Release();
    assert(pCanUnloadNow() == S_OK);

    FreeLibrary(hMod);
    CoUninitialize();
}

} // namespace

int wmain(int argc, wchar_t **argv) {
    assert(argc >= 2);
    testKeyTranslation();
    testComServerLifecycle(argv[1]);
    std::cout << "All ez75 TSF COM & key translation tests passed.\n";
    return 0;
}
