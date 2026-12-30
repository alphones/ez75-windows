#ifndef EZTSF_COMPOSITION_H
#define EZTSF_COMPOSITION_H

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <msctf.h>

#include "ezengine_core.h"

#include <atomic>
#include <functional>

namespace ez75::tsf {

class EzEditSession final : public ITfEditSession {
public:
    explicit EzEditSession(std::function<HRESULT(TfEditCookie)> fn);
    ~EzEditSession();

    // IUnknown
    STDMETHODIMP QueryInterface(REFIID riid, void **ppvObj) override;
    STDMETHODIMP_(ULONG) AddRef() override;
    STDMETHODIMP_(ULONG) Release() override;

    // ITfEditSession
    STDMETHODIMP DoEditSession(TfEditCookie ec) override;

private:
    std::atomic<LONG> refCount_{1};
    std::function<HRESULT(TfEditCookie)> fn_;
};

HRESULT requestEditSession(ITfContext *pic, TfClientId clientId, DWORD flags,
                           std::function<HRESULT(TfEditCookie)> fn);

struct DisplayAttrAtoms {
    TfGuidAtom input = TF_INVALID_GUIDATOM;
    TfGuidAtom converted = TF_INVALID_GUIDATOM;
    TfGuidAtom target = TF_INVALID_GUIDATOM;
};

HRESULT applyProcessResultInEditSession(TfEditCookie ec, ITfContext *pic,
                                        ITfCompositionSink *compSink,
                                        ITfComposition **ppComposition,
                                        const DisplayAttrAtoms &displayAttrs,
                                        const EzProcessResult &result,
                                        RECT *outCaretRect = nullptr,
                                        bool *outHasCaretRect = nullptr);

HRESULT terminateCompositionInEditSession(TfEditCookie ec, ITfContext *pic,
                                          ITfComposition **ppComposition);

} // namespace ez75::tsf

#endif
