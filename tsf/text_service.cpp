#include "text_service.h"

#include "composition.h"
#include "display_attribute.h"
#include "dllmain.h"
#include "guids.h"
#include "learning_sync.h"
#include "utf_util.h"

#include <new>
#include <string>

namespace ez75::tsf {

namespace {

constexpr TF_PRESERVEDKEY kPreservedLeftShift = {VK_SHIFT, TF_MOD_ON_KEYUP};
constexpr TF_PRESERVEDKEY kPreservedCtrlSpace = {VK_SPACE, TF_MOD_CONTROL};

constexpr wchar_t kDescLeftShift[] = L"Ez75 Toggle Chinese/English (Left Shift)";
constexpr wchar_t kDescCtrlSpace[] = L"Ez75 Toggle Chinese/English (Ctrl+Space)";

struct CandidateAltKeySpec {
    const GUID *guid;
    TF_PRESERVEDKEY key;
    const wchar_t *desc;
};

constexpr CandidateAltKeySpec kCandidateAltKeys[10] = {
    {&GUID_Ez75PreservedKeyAlt1, {'1', TF_MOD_ALT}, L"Ez75 Select Candidate 1 (Alt+1)"},
    {&GUID_Ez75PreservedKeyAlt2, {'2', TF_MOD_ALT}, L"Ez75 Select Candidate 2 (Alt+2)"},
    {&GUID_Ez75PreservedKeyAlt3, {'3', TF_MOD_ALT}, L"Ez75 Select Candidate 3 (Alt+3)"},
    {&GUID_Ez75PreservedKeyAlt4, {'4', TF_MOD_ALT}, L"Ez75 Select Candidate 4 (Alt+4)"},
    {&GUID_Ez75PreservedKeyAlt5, {'5', TF_MOD_ALT}, L"Ez75 Select Candidate 5 (Alt+5)"},
    {&GUID_Ez75PreservedKeyAlt6, {'6', TF_MOD_ALT}, L"Ez75 Select Candidate 6 (Alt+6)"},
    {&GUID_Ez75PreservedKeyAlt7, {'7', TF_MOD_ALT}, L"Ez75 Select Candidate 7 (Alt+7)"},
    {&GUID_Ez75PreservedKeyAlt8, {'8', TF_MOD_ALT}, L"Ez75 Select Candidate 8 (Alt+8)"},
    {&GUID_Ez75PreservedKeyAlt9, {'9', TF_MOD_ALT}, L"Ez75 Select Candidate 9 (Alt+9)"},
    {&GUID_Ez75PreservedKeyAlt0, {'0', TF_MOD_ALT}, L"Ez75 Select Candidate 10 (Alt+0)"},
};

void setCompartmentDword(ITfThreadMgr *threadMgr, TfClientId clientId,
                         REFGUID rguid, DWORD value) {
    if (threadMgr == nullptr) {
        return;
    }
    ITfCompartmentMgr *compMgr = nullptr;
    if (FAILED(threadMgr->QueryInterface(
            IID_ITfCompartmentMgr, reinterpret_cast<void **>(&compMgr))) ||
        compMgr == nullptr) {
        return;
    }
    ITfCompartment *comp = nullptr;
    if (SUCCEEDED(compMgr->GetCompartment(rguid, &comp)) && comp != nullptr) {
        VARIANT var;
        VariantInit(&var);
        var.vt = VT_I4;
        var.lVal = static_cast<LONG>(value);
        comp->SetValue(clientId, &var);
        VariantClear(&var);
        comp->Release();
    }
    compMgr->Release();
}

} // namespace

EzTextService::EzTextService() { DllAddRef(); }

EzTextService::~EzTextService() {
    hideCandidateWindow();
    candidateWindow_.reset();
    uninitLangBar();
    setActiveContext(nullptr);
    releaseComposition();
    DllRelease();
}

STDMETHODIMP EzTextService::QueryInterface(REFIID riid, void **ppvObj) {
    if (ppvObj == nullptr) {
        return E_POINTER;
    }
    *ppvObj = nullptr;

    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfTextInputProcessor) ||
        IsEqualIID(riid, IID_ITfTextInputProcessorEx)) {
        *ppvObj = static_cast<ITfTextInputProcessorEx *>(this);
    } else if (IsEqualIID(riid, IID_ITfThreadMgrEventSink)) {
        *ppvObj = static_cast<ITfThreadMgrEventSink *>(this);
    } else if (IsEqualIID(riid, IID_ITfKeyEventSink)) {
        *ppvObj = static_cast<ITfKeyEventSink *>(this);
    } else if (IsEqualIID(riid, IID_ITfCompositionSink)) {
        *ppvObj = static_cast<ITfCompositionSink *>(this);
    } else if (IsEqualIID(riid, IID_ITfDisplayAttributeProvider)) {
        *ppvObj = static_cast<ITfDisplayAttributeProvider *>(this);
    }

    if (*ppvObj != nullptr) {
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) EzTextService::AddRef() {
    return static_cast<ULONG>(++refCount_);
}

STDMETHODIMP_(ULONG) EzTextService::Release() {
    const LONG count = --refCount_;
    if (count == 0) {
        delete this;
    }
    return static_cast<ULONG>(count);
}

STDMETHODIMP EzTextService::Activate(ITfThreadMgr *ptim, TfClientId tid) {
    return ActivateEx(ptim, tid, 0);
}

STDMETHODIMP EzTextService::ActivateEx(ITfThreadMgr *ptim, TfClientId tid,
                                       DWORD dwFlags) {
    if (ptim == nullptr) {
        return E_INVALIDARG;
    }

    Deactivate();

    threadMgr_ = ptim;
    threadMgr_->AddRef();
    clientId_ = tid;
    activateFlags_ = dwFlags;

    settingsPath_ = resolveSettingsPath();
    learningPath_ = resolveLearningPath();
    settings_ = EzWindowsSettings{};
    settingsMtime_ = {};
    learningMtime_ = {};
    if (!settingsPath_.empty()) {
        loadSettings(settingsPath_, settings_, &settingsMtime_);
    }

    const std::string dictDir = resolveDictDir(g_hInst);
    if (!dictDir.empty()) {
        const std::string mainDict = dictDir + "\\ez75-main.ezdict";
        const std::string zhuyinDict = dictDir + "\\ez75-zhuyin.ezdict";
        const std::string lmPath = dictDir + "\\ez75-lm.ezlm";
        engineReady_ = engine_.init(mainDict, zhuyinDict, "", lmPath);
        if (engineReady_) {
            engine_.setConfig(settings_.core);
            if (!learningPath_.empty()) {
                syncLoadLearning(learningPath_, engine_.learningStore(),
                                 learningMtime_);
                engine_.syncAutoPhrasesToDict();
                engine_.setCustomFlushCallback([this](EzLearningStore &store) {
                    return syncSaveLearning(learningPath_, store,
                                            learningMtime_);
                });
            }
        }
    } else {
        engineReady_ = false;
    }

    if (!initThreadMgrEventSink()) {
        Deactivate();
        return E_FAIL;
    }
    if (!initKeyEventSink()) {
        Deactivate();
        return E_FAIL;
    }

    initDisplayAttributeAtom();
    initLangBar();
    isChineseMode_ = true;
    leftShiftTracker_.reset();
    syncPreservedKeys();
    updateInputModeCompartments();
    return S_OK;
}

STDMETHODIMP EzTextService::Deactivate() {
    hideCandidateWindow();
    if (composition_ != nullptr && threadMgr_ != nullptr) {
        ITfDocumentMgr *dim = nullptr;
        if (SUCCEEDED(threadMgr_->GetFocus(&dim)) && dim != nullptr) {
            ITfContext *ctx = nullptr;
            if (SUCCEEDED(dim->GetTop(&ctx)) && ctx != nullptr) {
                clearCompositionOnContext(ctx);
                ctx->Release();
            }
            dim->Release();
        }
    }
    releaseComposition();
    setActiveContext(nullptr);
    candidateWindow_.reset();
    uninitLangBar();

    if (engineReady_) {
        engine_.reset(true);
        engine_.flushLearning();
    }
    engineReady_ = false;
    leftShiftTracker_.reset();

    uninitPreservedKeys();
    uninitKeyEventSink();
    uninitThreadMgrEventSink();

    if (threadMgr_ != nullptr) {
        threadMgr_->Release();
        threadMgr_ = nullptr;
    }
    clientId_ = TF_CLIENTID_NULL;
    activateFlags_ = 0;
    return S_OK;
}

bool EzTextService::initThreadMgrEventSink() {
    if (threadMgr_ == nullptr) {
        return false;
    }
    ITfSource *source = nullptr;
    if (FAILED(threadMgr_->QueryInterface(
            IID_ITfSource, reinterpret_cast<void **>(&source))) ||
        source == nullptr) {
        return false;
    }
    const HRESULT hr = source->AdviseSink(
        IID_ITfThreadMgrEventSink,
        static_cast<ITfThreadMgrEventSink *>(this), &threadMgrEventSinkCookie_);
    source->Release();
    return SUCCEEDED(hr);
}

void EzTextService::uninitThreadMgrEventSink() {
    if (threadMgr_ == nullptr ||
        threadMgrEventSinkCookie_ == TF_INVALID_COOKIE) {
        return;
    }
    ITfSource *source = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(
            IID_ITfSource, reinterpret_cast<void **>(&source))) &&
        source != nullptr) {
        source->UnadviseSink(threadMgrEventSinkCookie_);
        source->Release();
    }
    threadMgrEventSinkCookie_ = TF_INVALID_COOKIE;
}

bool EzTextService::initKeyEventSink() {
    if (threadMgr_ == nullptr) {
        return false;
    }
    ITfKeystrokeMgr *keyMgr = nullptr;
    if (FAILED(threadMgr_->QueryInterface(
            IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&keyMgr))) ||
        keyMgr == nullptr) {
        return false;
    }
    const HRESULT hr =
        keyMgr->AdviseKeyEventSink(clientId_, static_cast<ITfKeyEventSink *>(this), TRUE);
    keyMgr->Release();
    return SUCCEEDED(hr);
}

void EzTextService::uninitKeyEventSink() {
    if (threadMgr_ == nullptr || clientId_ == TF_CLIENTID_NULL) {
        return;
    }
    ITfKeystrokeMgr *keyMgr = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(
            IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&keyMgr))) &&
        keyMgr != nullptr) {
        keyMgr->UnadviseKeyEventSink(clientId_);
        keyMgr->Release();
    }
}

void EzTextService::syncPreservedKeys() {
    if (threadMgr_ == nullptr || clientId_ == TF_CLIENTID_NULL) {
        return;
    }
    ITfKeystrokeMgr *keyMgr = nullptr;
    if (FAILED(threadMgr_->QueryInterface(
            IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&keyMgr))) ||
        keyMgr == nullptr) {
        return;
    }

    const bool wantShift = isShiftToggleEnabled();
    if (wantShift && !leftShiftPreserved_) {
        if (SUCCEEDED(keyMgr->PreserveKey(
                clientId_, GUID_Ez75PreservedKeyLeftShift, &kPreservedLeftShift,
                kDescLeftShift, static_cast<ULONG>(wcslen(kDescLeftShift))))) {
            leftShiftPreserved_ = true;
        }
    } else if (!wantShift && leftShiftPreserved_) {
        keyMgr->UnpreserveKey(GUID_Ez75PreservedKeyLeftShift,
                              &kPreservedLeftShift);
        leftShiftPreserved_ = false;
    }

    const bool wantCtrlSpace = isCtrlSpaceToggleEnabled();
    if (wantCtrlSpace && !ctrlSpacePreserved_) {
        if (SUCCEEDED(keyMgr->PreserveKey(
                clientId_, GUID_Ez75PreservedKeyCtrlSpace, &kPreservedCtrlSpace,
                kDescCtrlSpace, static_cast<ULONG>(wcslen(kDescCtrlSpace))))) {
            ctrlSpacePreserved_ = true;
        }
    } else if (!wantCtrlSpace && ctrlSpacePreserved_) {
        keyMgr->UnpreserveKey(GUID_Ez75PreservedKeyCtrlSpace,
                              &kPreservedCtrlSpace);
        ctrlSpacePreserved_ = false;
    }

    keyMgr->Release();
}

void EzTextService::uninitPreservedKeys() {
    uninitCandidateAltKeys();
    if (threadMgr_ == nullptr) {
        leftShiftPreserved_ = false;
        ctrlSpacePreserved_ = false;
        return;
    }
    ITfKeystrokeMgr *keyMgr = nullptr;
    if (SUCCEEDED(threadMgr_->QueryInterface(
            IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&keyMgr))) &&
        keyMgr != nullptr) {
        if (leftShiftPreserved_) {
            keyMgr->UnpreserveKey(GUID_Ez75PreservedKeyLeftShift,
                                  &kPreservedLeftShift);
            leftShiftPreserved_ = false;
        }
        if (ctrlSpacePreserved_) {
            keyMgr->UnpreserveKey(GUID_Ez75PreservedKeyCtrlSpace,
                                  &kPreservedCtrlSpace);
            ctrlSpacePreserved_ = false;
        }
        keyMgr->Release();
    } else {
        leftShiftPreserved_ = false;
        ctrlSpacePreserved_ = false;
    }
}

void EzTextService::syncCandidateAltKeys() {
    const bool want = isChineseMode_ && engineReady_ &&
                      (engine_.mode() == EzMode::SENTENCE ||
                       engine_.mode() == EzMode::SHOWING);
    if (want == candidateAltPreserved_) {
        return;
    }
    if (!want) {
        uninitCandidateAltKeys();
        return;
    }
    if (threadMgr_ == nullptr || clientId_ == TF_CLIENTID_NULL) {
        return;
    }
    ITfKeystrokeMgr *keyMgr = nullptr;
    if (FAILED(threadMgr_->QueryInterface(
            IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&keyMgr))) ||
        keyMgr == nullptr) {
        return;
    }
    bool anyOk = false;
    for (const auto &spec : kCandidateAltKeys) {
        if (SUCCEEDED(keyMgr->PreserveKey(
                clientId_, *spec.guid, &spec.key, spec.desc,
                static_cast<ULONG>(wcslen(spec.desc))))) {
            anyOk = true;
        }
    }
    candidateAltPreserved_ = anyOk;
    keyMgr->Release();
}

void EzTextService::uninitCandidateAltKeys() {
    if (!candidateAltPreserved_) {
        return;
    }
    if (threadMgr_ != nullptr) {
        ITfKeystrokeMgr *keyMgr = nullptr;
        if (SUCCEEDED(threadMgr_->QueryInterface(
                IID_ITfKeystrokeMgr, reinterpret_cast<void **>(&keyMgr))) &&
            keyMgr != nullptr) {
            for (const auto &spec : kCandidateAltKeys) {
                keyMgr->UnpreserveKey(*spec.guid, &spec.key);
            }
            keyMgr->Release();
        }
    }
    candidateAltPreserved_ = false;
}

void EzTextService::initLangBar() {
    if (threadMgr_ == nullptr || langBarButton_ != nullptr) {
        return;
    }
    ITfLangBarItemMgr *mgr = nullptr;
    if (FAILED(threadMgr_->QueryInterface(
            IID_ITfLangBarItemMgr, reinterpret_cast<void **>(&mgr))) ||
        mgr == nullptr) {
        return;
    }
    auto *btn = new (std::nothrow) EzLangBarButton(
        [this]() { return isChineseMode_; },
        [this]() { toggleChineseMode(activeContext_); },
        [this]() { openSettingsApp(); });
    if (btn != nullptr) {
        if (SUCCEEDED(mgr->AddItem(btn))) {
            langBarButton_ = btn;
        } else {
            btn->Release();
        }
    }
    mgr->Release();
}

void EzTextService::uninitLangBar() {
    if (langBarButton_ == nullptr) {
        return;
    }
    if (threadMgr_ != nullptr) {
        ITfLangBarItemMgr *mgr = nullptr;
        if (SUCCEEDED(threadMgr_->QueryInterface(
                IID_ITfLangBarItemMgr, reinterpret_cast<void **>(&mgr))) &&
            mgr != nullptr) {
            mgr->RemoveItem(langBarButton_);
            mgr->Release();
        }
    }
    langBarButton_->Release();
    langBarButton_ = nullptr;
}

void EzTextService::setActiveContext(ITfContext *pic) {
    if (activeContext_ == pic) {
        return;
    }
    if (activeContext_ != nullptr) {
        activeContext_->Release();
    }
    activeContext_ = pic;
    if (activeContext_ != nullptr) {
        activeContext_->AddRef();
    }
}

void EzTextService::ensureCandidateWindow() {
    if (!candidateWindow_) {
        candidateWindow_ = std::make_unique<CandidateWindow>();
        candidateWindow_->setOnSelectCallback(
            [this](size_t idx) { onCandidateClicked(idx); });
    }
    if (candidateWindow_->hwnd() == nullptr) {
        candidateWindow_->create(g_hInst);
    }
}

void EzTextService::hideCandidateWindow() {
    if (candidateWindow_) {
        candidateWindow_->hide();
    }
}

void EzTextService::applyProcessResultAndUi(ITfContext *pic,
                                            EzProcessResult res) {
    if (pic == nullptr) {
        return;
    }
    setActiveContext(pic);
    requestEditSession(
        pic, clientId_, TF_ES_READWRITE,
        [this, pic, res = std::move(res)](TfEditCookie ec) -> HRESULT {
            RECT caretRc{};
            bool hasCaret = false;
            const HRESULT hr = applyProcessResultInEditSession(
                ec, pic, static_cast<ITfCompositionSink *>(this), &composition_,
                displayAttrs_, res, &caretRc, &hasCaret);
            if (res.ui.showCandidateWindow) {
                ensureCandidateWindow();
                if (!hasCaret) {
                    caretRc = RECT{100, 100, 101, 120};
                }
                candidateWindow_->updateAndShow(res.ui, caretRc);
            } else {
                hideCandidateWindow();
            }
            return hr;
        });
}

void EzTextService::onCandidateClicked(size_t indexInPage) {
    if (!engineReady_ || activeContext_ == nullptr) {
        return;
    }
    EzProcessResult res = engine_.selectCandidateAt(indexInPage);
    if (res.uiDirty || !res.commitUtf8.empty()) {
        applyProcessResultAndUi(activeContext_, std::move(res));
    }
    syncCandidateAltKeys();
}

void EzTextService::initDisplayAttributeAtom() {
    displayAttrs_ = DisplayAttrAtoms{};
    ITfCategoryMgr *catMgr = nullptr;
    if (SUCCEEDED(CoCreateInstance(CLSID_TF_CategoryMgr, nullptr,
                                   CLSCTX_INPROC_SERVER, IID_ITfCategoryMgr,
                                   reinterpret_cast<void **>(&catMgr))) &&
        catMgr != nullptr) {
        catMgr->RegisterGUID(GUID_Ez75DisplayAttributeInput,
                             &displayAttrs_.input);
        catMgr->RegisterGUID(GUID_Ez75DisplayAttributeConverted,
                             &displayAttrs_.converted);
        catMgr->RegisterGUID(GUID_Ez75DisplayAttributeTarget,
                             &displayAttrs_.target);
        catMgr->Release();
    }
}

void EzTextService::updateInputModeCompartments() {
    setCompartmentDword(threadMgr_, clientId_, GUID_COMPARTMENT_KEYBOARD_OPENCLOSE,
                        1);
    const DWORD conversion = isChineseMode_
                                 ? (TF_CONVERSIONMODE_NATIVE |
                                    TF_CONVERSIONMODE_SYMBOL)
                                 : TF_CONVERSIONMODE_ALPHANUMERIC;
    setCompartmentDword(threadMgr_, clientId_,
                        GUID_COMPARTMENT_KEYBOARD_INPUTMODE_CONVERSION,
                        conversion);
}

void EzTextService::openSettingsApp() {
    const std::wstring exePath = resolveSettingsExePath(g_hInst);
    if (exePath.empty()) {
        return;
    }
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION pi{};
    std::wstring cmdLine = L"\"" + exePath + L"\"";
    if (CreateProcessW(exePath.c_str(), cmdLine.data(), nullptr, nullptr, FALSE,
                       0, nullptr, nullptr, &si, &pi)) {
        CloseHandle(pi.hThread);
        CloseHandle(pi.hProcess);
    }
}

void EzTextService::maybeReloadSettings() {
    if (!engineReady_ || settingsPath_.empty()) {
        return;
    }
    if (reloadSettingsIfChanged(settingsPath_, settingsMtime_, settings_)) {
        engine_.setConfig(settings_.core);
        syncPreservedKeys();
    }
}

bool EzTextService::isShiftToggleEnabled() const {
    return settings_.toggleKey == ToggleKeyMode::Both ||
           settings_.toggleKey == ToggleKeyMode::Shift;
}

bool EzTextService::isCtrlSpaceToggleEnabled() const {
    return settings_.toggleKey == ToggleKeyMode::Both ||
           settings_.toggleKey == ToggleKeyMode::CtrlSpace;
}

void EzTextService::toggleChineseMode(ITfContext *pic) {
    isChineseMode_ = !isChineseMode_;
    hideCandidateWindow();
    uninitCandidateAltKeys();
    if (engineReady_) {
        engine_.reset(true);
        engine_.flushLearning();
    }
    if (pic != nullptr && composition_ != nullptr) {
        clearCompositionOnContext(pic);
    }
    updateInputModeCompartments();
    if (langBarButton_ != nullptr) {
        langBarButton_->notifyUpdate();
    }
}

void EzTextService::clearCompositionOnContext(ITfContext *pic) {
    if (pic == nullptr || composition_ == nullptr) {
        return;
    }
    requestEditSession(
        pic, clientId_, TF_ES_READWRITE,
        [this, pic](TfEditCookie ec) -> HRESULT {
            return terminateCompositionInEditSession(ec, pic, &composition_);
        });
}

void EzTextService::releaseComposition() {
    if (composition_ != nullptr) {
        composition_->Release();
        composition_ = nullptr;
    }
}

// ITfThreadMgrEventSink
STDMETHODIMP EzTextService::OnInitDocumentMgr(ITfDocumentMgr *pdim) {
    UNREFERENCED_PARAMETER(pdim);
    return S_OK;
}

STDMETHODIMP EzTextService::OnUninitDocumentMgr(ITfDocumentMgr *pdim) {
    UNREFERENCED_PARAMETER(pdim);
    return S_OK;
}

STDMETHODIMP EzTextService::OnSetFocus(ITfDocumentMgr *pdimFocus,
                                       ITfDocumentMgr *pdimPrevFocus) {
    UNREFERENCED_PARAMETER(pdimFocus);
    hideCandidateWindow();
    if (pdimPrevFocus != nullptr && composition_ != nullptr) {
        ITfContext *prevCtx = nullptr;
        if (SUCCEEDED(pdimPrevFocus->GetTop(&prevCtx)) && prevCtx != nullptr) {
            clearCompositionOnContext(prevCtx);
            prevCtx->Release();
        }
    }
    setActiveContext(nullptr);
    leftShiftTracker_.reset();
    uninitCandidateAltKeys();
    if (engineReady_) {
        engine_.reset(true);
        engine_.flushLearning();
    }
    maybeReloadSettings();
    return S_OK;
}

STDMETHODIMP EzTextService::OnPushContext(ITfContext *pic) {
    UNREFERENCED_PARAMETER(pic);
    return S_OK;
}

STDMETHODIMP EzTextService::OnPopContext(ITfContext *pic) {
    UNREFERENCED_PARAMETER(pic);
    return S_OK;
}

// ITfKeyEventSink
STDMETHODIMP EzTextService::OnSetFocus(BOOL fForeground) {
    if (!fForeground) {
        hideCandidateWindow();
        leftShiftTracker_.reset();
        uninitCandidateAltKeys();
        if (engineReady_) {
            engine_.flushLearning();
        }
    }
    return S_OK;
}

STDMETHODIMP EzTextService::OnTestKeyDown(ITfContext *pic, WPARAM wParam,
                                          LPARAM lParam, BOOL *pfEaten) {
    if (pfEaten == nullptr) {
        return E_INVALIDARG;
    }
    *pfEaten = FALSE;

    // Always track Left Shift solo press even when currently in English mode
    const bool ctrlDown = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool altDown = (GetKeyState(VK_MENU) & 0x8000) != 0;
    leftShiftTracker_.onKeyDown(wParam, lParam, ctrlDown, altDown);

    if (!isChineseMode_ || !engineReady_) {
        return S_OK;
    }

    const UINT vk = static_cast<UINT>(wParam);
    BYTE kbdState[256]{};
    if (!GetKeyboardState(kbdState)) {
        return S_OK;
    }
    const HKL hkl = GetKeyboardLayout(0);
    const EzKeyEvent ev =
        translateWinKeyToEzKeyEvent(wParam, lParam, kbdState, hkl);

    if (engine_.mode() == EzMode::IDLE) {
        maybeReloadSettings();
    }

    if (engine_.willHandleKeyEvent(ev)) {
        *pfEaten = TRUE;
        return S_OK;
    }

    // Unhandled non-modifier key while in temporary ENGLISH mode: commit buffer
    // first, then let the application handle the key.
    if (engine_.mode() == EzMode::ENGLISH && !isPureModifierVk(vk)) {
        EzProcessResult res = engine_.handleKeyEvent(ev);
        if (pic != nullptr &&
            (!res.commitUtf8.empty() || composition_ != nullptr ||
             res.uiDirty)) {
            applyProcessResultAndUi(pic, std::move(res));
        }
        *pfEaten = FALSE;
        return S_OK;
    }

    // Clear Bigram / auto-phrase context when user presses unhandled keys in IDLE
    if (engine_.mode() == EzMode::IDLE && !isPureModifierVk(vk) && !ev.ctrl &&
        !ev.alt && !ev.win) {
        engine_.onUnhandledKeyInIdle();
    }

    return S_OK;
}

STDMETHODIMP EzTextService::OnKeyDown(ITfContext *pic, WPARAM wParam,
                                      LPARAM lParam, BOOL *pfEaten) {
    if (pfEaten == nullptr) {
        return E_INVALIDARG;
    }
    *pfEaten = FALSE;

    const bool ctrlDown = (GetKeyState(VK_CONTROL) & 0x8000) != 0;
    const bool altDown = (GetKeyState(VK_MENU) & 0x8000) != 0;
    leftShiftTracker_.onKeyDown(wParam, lParam, ctrlDown, altDown);

    if (!isChineseMode_ || !engineReady_) {
        return S_OK;
    }

    BYTE kbdState[256]{};
    if (!GetKeyboardState(kbdState)) {
        return S_OK;
    }
    const HKL hkl = GetKeyboardLayout(0);
    const EzKeyEvent ev =
        translateWinKeyToEzKeyEvent(wParam, lParam, kbdState, hkl);

    EzProcessResult res = engine_.handleKeyEvent(ev);
    *pfEaten = res.handled ? TRUE : FALSE;

    if (pic != nullptr && (res.uiDirty || !res.commitUtf8.empty())) {
        applyProcessResultAndUi(pic, std::move(res));
    }
    syncCandidateAltKeys();

    return S_OK;
}

STDMETHODIMP EzTextService::OnTestKeyUp(ITfContext *pic, WPARAM wParam,
                                        LPARAM lParam, BOOL *pfEaten) {
    UNREFERENCED_PARAMETER(pic);
    UNREFERENCED_PARAMETER(wParam);
    UNREFERENCED_PARAMETER(lParam);
    if (pfEaten == nullptr) {
        return E_INVALIDARG;
    }
    *pfEaten = FALSE;
    return S_OK;
}

STDMETHODIMP EzTextService::OnKeyUp(ITfContext *pic, WPARAM wParam,
                                    LPARAM lParam, BOOL *pfEaten) {
    UNREFERENCED_PARAMETER(pic);
    UNREFERENCED_PARAMETER(wParam);
    UNREFERENCED_PARAMETER(lParam);
    if (pfEaten == nullptr) {
        return E_INVALIDARG;
    }
    *pfEaten = FALSE;
    return S_OK;
}

STDMETHODIMP EzTextService::OnPreservedKey(ITfContext *pic, REFGUID rguid,
                                           BOOL *pfEaten) {
    if (pfEaten == nullptr) {
        return E_INVALIDARG;
    }
    *pfEaten = FALSE;

    if (IsEqualGUID(rguid, GUID_Ez75PreservedKeyLeftShift) &&
        isShiftToggleEnabled()) {
        if (leftShiftTracker_.consumeIfLeftShiftOnly()) {
            toggleChineseMode(pic);
            *pfEaten = TRUE;
        }
        return S_OK;
    }
    if (IsEqualGUID(rguid, GUID_Ez75PreservedKeyCtrlSpace) &&
        isCtrlSpaceToggleEnabled()) {
        leftShiftTracker_.reset();
        toggleChineseMode(pic);
        *pfEaten = TRUE;
        return S_OK;
    }

    for (size_t i = 0; i < 10; ++i) {
        if (IsEqualGUID(rguid, *kCandidateAltKeys[i].guid)) {
            if (isChineseMode_ && engineReady_) {
                leftShiftTracker_.reset();
                EzProcessResult res = engine_.selectCandidateAt(i);
                if (res.handled) {
                    *pfEaten = TRUE;
                    ITfContext *targetCtx =
                        (pic != nullptr) ? pic : activeContext_;
                    if (targetCtx != nullptr &&
                        (res.uiDirty || !res.commitUtf8.empty())) {
                        applyProcessResultAndUi(targetCtx, std::move(res));
                    }
                    syncCandidateAltKeys();
                }
            }
            return S_OK;
        }
    }
    return S_OK;
}

// ITfCompositionSink
STDMETHODIMP
EzTextService::OnCompositionTerminated(TfEditCookie ecWrite,
                                       ITfComposition *pComposition) {
    UNREFERENCED_PARAMETER(ecWrite);
    hideCandidateWindow();
    uninitCandidateAltKeys();
    if (pComposition == composition_) {
        releaseComposition();
    }
    if (engineReady_) {
        engine_.reset(true);
    }
    return S_OK;
}

// ITfDisplayAttributeProvider
STDMETHODIMP EzTextService::EnumDisplayAttributeInfo(
    IEnumTfDisplayAttributeInfo **ppEnum) {
    if (ppEnum == nullptr) {
        return E_INVALIDARG;
    }
    *ppEnum = nullptr;
    auto *en = new (std::nothrow) EzEnumDisplayAttributeInfo();
    if (en == nullptr) {
        return E_OUTOFMEMORY;
    }
    *ppEnum = en;
    return S_OK;
}

STDMETHODIMP
EzTextService::GetDisplayAttributeInfo(REFGUID guid,
                                       ITfDisplayAttributeInfo **ppInfo) {
    if (ppInfo == nullptr) {
        return E_INVALIDARG;
    }
    *ppInfo = nullptr;

    if (IsEqualGUID(guid, GUID_Ez75DisplayAttributeInput)) {
        auto *info = new (std::nothrow)
            EzDisplayAttributeInfo(DisplayAttrKind::Input);
        if (info == nullptr) {
            return E_OUTOFMEMORY;
        }
        *ppInfo = info;
        return S_OK;
    }
    if (IsEqualGUID(guid, GUID_Ez75DisplayAttributeConverted)) {
        auto *info = new (std::nothrow)
            EzDisplayAttributeInfo(DisplayAttrKind::Converted);
        if (info == nullptr) {
            return E_OUTOFMEMORY;
        }
        *ppInfo = info;
        return S_OK;
    }
    if (IsEqualGUID(guid, GUID_Ez75DisplayAttributeTarget)) {
        auto *info = new (std::nothrow)
            EzDisplayAttributeInfo(DisplayAttrKind::Target);
        if (info == nullptr) {
            return E_OUTOFMEMORY;
        }
        *ppInfo = info;
        return S_OK;
    }
    return E_INVALIDARG;
}

} // namespace ez75::tsf
