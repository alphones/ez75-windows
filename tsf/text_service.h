#ifndef EZTSF_TEXT_SERVICE_H
#define EZTSF_TEXT_SERVICE_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <msctf.h>

#include "candidate_window.h"
#include "composition.h"
#include "config_store.h"
#include "ezengine_core.h"
#include "key_translator.h"
#include "lang_bar.h"

#include <atomic>
#include <memory>
#include <string>

namespace ez75::tsf {

class EzTextService final : public ITfTextInputProcessorEx,
                            public ITfThreadMgrEventSink,
                            public ITfKeyEventSink,
                            public ITfCompositionSink,
                            public ITfDisplayAttributeProvider {
public:
    EzTextService();
    ~EzTextService();

    EzTextService(const EzTextService &) = delete;
    EzTextService &operator=(const EzTextService &) = delete;

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfTextInputProcessor
    STDMETHODIMP Activate(ITfThreadMgr *ptim, TfClientId tid) override;
    STDMETHODIMP Deactivate() override;

    // ITfTextInputProcessorEx
    STDMETHODIMP ActivateEx(ITfThreadMgr *ptim, TfClientId tid,
                            DWORD dwFlags) override;

    // ITfThreadMgrEventSink
    STDMETHODIMP OnInitDocumentMgr(ITfDocumentMgr *pdim) override;
    STDMETHODIMP OnUninitDocumentMgr(ITfDocumentMgr *pdim) override;
    STDMETHODIMP OnSetFocus(ITfDocumentMgr *pdimFocus,
                            ITfDocumentMgr *pdimPrevFocus) override;
    STDMETHODIMP OnPushContext(ITfContext *pic) override;
    STDMETHODIMP OnPopContext(ITfContext *pic) override;

    // ITfKeyEventSink
    STDMETHODIMP OnSetFocus(BOOL fForeground) override;
    STDMETHODIMP OnTestKeyDown(ITfContext *pic, WPARAM wParam, LPARAM lParam,
                               BOOL *pfEaten) override;
    STDMETHODIMP OnKeyDown(ITfContext *pic, WPARAM wParam, LPARAM lParam,
                           BOOL *pfEaten) override;
    STDMETHODIMP OnTestKeyUp(ITfContext *pic, WPARAM wParam, LPARAM lParam,
                             BOOL *pfEaten) override;
    STDMETHODIMP OnKeyUp(ITfContext *pic, WPARAM wParam, LPARAM lParam,
                         BOOL *pfEaten) override;
    STDMETHODIMP OnPreservedKey(ITfContext *pic, REFGUID rguid,
                                BOOL *pfEaten) override;

    // ITfCompositionSink
    STDMETHODIMP OnCompositionTerminated(TfEditCookie ecWrite,
                                         ITfComposition *pComposition) override;

    // ITfDisplayAttributeProvider
    STDMETHODIMP
    EnumDisplayAttributeInfo(IEnumTfDisplayAttributeInfo **ppEnum) override;
    STDMETHODIMP
    GetDisplayAttributeInfo(REFGUID guid,
                            ITfDisplayAttributeInfo **ppInfo) override;

private:
    bool initThreadMgrEventSink();
    void uninitThreadMgrEventSink();
    bool initKeyEventSink();
    void uninitKeyEventSink();
    void syncPreservedKeys();
    void uninitPreservedKeys();
    void syncCandidateAltKeys();
    void uninitCandidateAltKeys();
    void initLangBar();
    void uninitLangBar();
    void initDisplayAttributeAtom();
    void updateInputModeCompartments();
    void toggleChineseMode(ITfContext *pic);
    void openSettingsApp();
    void maybeReloadSettings();
    bool isShiftToggleEnabled() const;
    bool isCtrlSpaceToggleEnabled() const;
    void setActiveContext(ITfContext *pic);
    void ensureCandidateWindow();
    void hideCandidateWindow();
    void applyProcessResultAndUi(ITfContext *pic, EzProcessResult res);
    void onCandidateClicked(size_t indexInPage);
    void clearCompositionOnContext(ITfContext *pic);
    void releaseComposition();

    std::atomic<LONG> refCount_{1};

    ITfThreadMgr *threadMgr_ = nullptr;
    TfClientId clientId_ = TF_CLIENTID_NULL;
    DWORD activateFlags_ = 0;
    DWORD threadMgrEventSinkCookie_ = TF_INVALID_COOKIE;

    ITfComposition *composition_ = nullptr;
    ITfContext *activeContext_ = nullptr;
    DisplayAttrAtoms displayAttrs_{};

    std::unique_ptr<CandidateWindow> candidateWindow_;
    EzLangBarButton *langBarButton_ = nullptr;

    EzCoreEngine engine_;
    bool engineReady_ = false;
    bool isChineseMode_ = true;
    bool leftShiftPreserved_ = false;
    bool ctrlSpacePreserved_ = false;
    bool candidateAltPreserved_ = false;
    LeftShiftOnlyTracker leftShiftTracker_;

    EzWindowsSettings settings_;
    std::string settingsPath_;
    FILETIME settingsMtime_{};
    std::string learningPath_;
    FILETIME learningMtime_{};
};

} // namespace ez75::tsf

#endif
