#include "composition.h"

#include "dllmain.h"
#include "utf_util.h"

#include <new>
#include <string>

namespace ez75::tsf {

namespace {

void setRangeDisplayAttribute(TfEditCookie ec, ITfContext *pic,
                              ITfRange *range, TfGuidAtom atom) {
    if (pic == nullptr || range == nullptr || atom == TF_INVALID_GUIDATOM) {
        return;
    }
    ITfProperty *prop = nullptr;
    if (SUCCEEDED(pic->GetProperty(GUID_PROP_ATTRIBUTE, &prop)) &&
        prop != nullptr) {
        VARIANT var;
        VariantInit(&var);
        var.vt = VT_I4;
        var.lVal = static_cast<LONG>(atom);
        prop->SetValue(ec, range, &var);
        VariantClear(&var);
        prop->Release();
    }
}

void clearRangeDisplayAttribute(TfEditCookie ec, ITfContext *pic,
                                ITfRange *range) {
    if (pic == nullptr || range == nullptr) {
        return;
    }
    ITfProperty *prop = nullptr;
    if (SUCCEEDED(pic->GetProperty(GUID_PROP_ATTRIBUTE, &prop)) &&
        prop != nullptr) {
        prop->Clear(ec, range);
        prop->Release();
    }
}

void setSelectionAtRangeEnd(TfEditCookie ec, ITfContext *pic, ITfRange *range) {
    if (pic == nullptr || range == nullptr) {
        return;
    }
    ITfRange *endRange = nullptr;
    if (SUCCEEDED(range->Clone(&endRange)) && endRange != nullptr) {
        endRange->Collapse(ec, TF_ANCHOR_END);
        TF_SELECTION sel{};
        sel.range = endRange;
        sel.style.ase = TF_AE_NONE;
        sel.style.fInterimChar = FALSE;
        pic->SetSelection(ec, 1, &sel);
        endRange->Release();
    }
}

bool ensureCompositionStarted(TfEditCookie ec, ITfContext *pic,
                              ITfCompositionSink *compSink,
                              ITfComposition **ppComposition) {
    if (*ppComposition != nullptr) {
        return true;
    }
    if (pic == nullptr || compSink == nullptr) {
        return false;
    }

    ITfInsertAtSelection *insertAtSel = nullptr;
    if (FAILED(pic->QueryInterface(IID_ITfInsertAtSelection,
                                   reinterpret_cast<void **>(&insertAtSel))) ||
        insertAtSel == nullptr) {
        return false;
    }

    ITfRange *range = nullptr;
    HRESULT hr = insertAtSel->InsertTextAtSelection(
        ec, TF_IAS_QUERYONLY, nullptr, 0, &range);
    insertAtSel->Release();
    if (FAILED(hr) || range == nullptr) {
        return false;
    }

    ITfContextComposition *ctxComp = nullptr;
    if (SUCCEEDED(pic->QueryInterface(IID_ITfContextComposition,
                                      reinterpret_cast<void **>(&ctxComp))) &&
        ctxComp != nullptr) {
        ITfComposition *comp = nullptr;
        hr = ctxComp->StartComposition(ec, range, compSink, &comp);
        ctxComp->Release();
        if (SUCCEEDED(hr) && comp != nullptr) {
            *ppComposition = comp;
        }
    }
    range->Release();
    return *ppComposition != nullptr;
}

void insertDirectCommitText(TfEditCookie ec, ITfContext *pic,
                            const std::wstring &text) {
    if (pic == nullptr || text.empty()) {
        return;
    }
    ITfInsertAtSelection *insertAtSel = nullptr;
    if (FAILED(pic->QueryInterface(IID_ITfInsertAtSelection,
                                   reinterpret_cast<void **>(&insertAtSel))) ||
        insertAtSel == nullptr) {
        return;
    }

    ITfRange *range = nullptr;
    if (SUCCEEDED(insertAtSel->InsertTextAtSelection(
            ec, TF_IAS_NOQUERY, text.c_str(),
            static_cast<LONG>(text.size()), &range))) {
        if (range != nullptr) {
            setSelectionAtRangeEnd(ec, pic, range);
            range->Release();
        }
    }
    insertAtSel->Release();
}

bool queryCaretRect(TfEditCookie ec, ITfContext *pic,
                    ITfComposition *composition, RECT &outRect) {
    outRect = {};
    if (pic == nullptr) {
        return false;
    }

    ITfContextView *view = nullptr;
    if (FAILED(pic->GetActiveView(&view)) || view == nullptr) {
        return false;
    }

    ITfRange *range = nullptr;
    if (composition != nullptr) {
        composition->GetRange(&range);
    } else {
        TF_SELECTION sel{};
        ULONG fetched = 0;
        if (SUCCEEDED(pic->GetSelection(ec, TF_DEFAULT_SELECTION, 1, &sel,
                                        &fetched)) &&
            fetched == 1) {
            range = sel.range;
        }
    }

    bool ok = false;
    if (range != nullptr) {
        BOOL clipped = FALSE;
        RECT rc{};
        if (SUCCEEDED(view->GetTextExt(ec, range, &rc, &clipped)) &&
            !(rc.left == 0 && rc.right == 0 && rc.top == 0 && rc.bottom == 0)) {
            outRect = rc;
            ok = true;
        }
        range->Release();
    }

    if (!ok) {
        HWND hwnd = nullptr;
        if (SUCCEEDED(view->GetWnd(&hwnd)) && hwnd != nullptr) {
            POINT pt{};
            if (GetCaretPos(&pt) && ClientToScreen(hwnd, &pt)) {
                outRect = RECT{pt.x, pt.y, pt.x + 1, pt.y + 20};
                ok = true;
            } else {
                RECT wr{};
                if (GetWindowRect(hwnd, &wr)) {
                    outRect = RECT{wr.left + 12, wr.top + 36, wr.left + 13,
                                   wr.top + 56};
                    ok = true;
                }
            }
        }
    }

    view->Release();
    return ok;
}

} // namespace

EzEditSession::EzEditSession(std::function<HRESULT(TfEditCookie)> fn)
    : fn_(std::move(fn)) {
    DllAddRef();
}

EzEditSession::~EzEditSession() { DllRelease(); }

STDMETHODIMP EzEditSession::QueryInterface(REFIID riid, void **ppvObj) {
    if (ppvObj == nullptr) {
        return E_POINTER;
    }
    *ppvObj = nullptr;
    if (IsEqualIID(riid, IID_IUnknown) ||
        IsEqualIID(riid, IID_ITfEditSession)) {
        *ppvObj = static_cast<ITfEditSession *>(this);
        AddRef();
        return S_OK;
    }
    return E_NOINTERFACE;
}

STDMETHODIMP_(ULONG) EzEditSession::AddRef() {
    return static_cast<ULONG>(++refCount_);
}

STDMETHODIMP_(ULONG) EzEditSession::Release() {
    const LONG count = --refCount_;
    if (count == 0) {
        delete this;
    }
    return static_cast<ULONG>(count);
}

STDMETHODIMP EzEditSession::DoEditSession(TfEditCookie ec) {
    return fn_ ? fn_(ec) : S_OK;
}

HRESULT requestEditSession(ITfContext *pic, TfClientId clientId, DWORD flags,
                           std::function<HRESULT(TfEditCookie)> fn) {
    if (pic == nullptr) {
        return E_INVALIDARG;
    }

    auto *session = new (std::nothrow) EzEditSession(std::move(fn));
    if (session == nullptr) {
        return E_OUTOFMEMORY;
    }

    HRESULT hrSession = S_OK;
    HRESULT hr = pic->RequestEditSession(clientId, session,
                                         TF_ES_SYNC | flags, &hrSession);
    if (hr == TF_E_SYNCHRONOUS) {
        hr = pic->RequestEditSession(clientId, session, TF_ES_ASYNC | flags,
                                     &hrSession);
    }
    session->Release();
    return FAILED(hr) ? hr : hrSession;
}

HRESULT terminateCompositionInEditSession(TfEditCookie ec, ITfContext *pic,
                                          ITfComposition **ppComposition) {
    if (ppComposition == nullptr || *ppComposition == nullptr) {
        return S_OK;
    }

    ITfComposition *comp = *ppComposition;
    ITfRange *range = nullptr;
    if (SUCCEEDED(comp->GetRange(&range)) && range != nullptr) {
        clearRangeDisplayAttribute(ec, pic, range);
        range->SetText(ec, 0, L"", 0);
        setSelectionAtRangeEnd(ec, pic, range);
        range->Release();
    }
    comp->EndComposition(ec);
    comp->Release();
    *ppComposition = nullptr;
    return S_OK;
}

HRESULT applyProcessResultInEditSession(TfEditCookie ec, ITfContext *pic,
                                        ITfCompositionSink *compSink,
                                        ITfComposition **ppComposition,
                                        const DisplayAttrAtoms &displayAttrs,
                                        const EzProcessResult &result,
                                        RECT *outCaretRect,
                                        bool *outHasCaretRect) {
    if (outHasCaretRect != nullptr) {
        *outHasCaretRect = false;
    }
    if (pic == nullptr || ppComposition == nullptr) {
        return E_INVALIDARG;
    }

    // 1. Commit text (if any) and finalize the previous composition
    if (!result.commitUtf8.empty()) {
        const std::wstring commitW = utf8ToWide(result.commitUtf8);
        if (*ppComposition != nullptr) {
            ITfComposition *comp = *ppComposition;
            ITfRange *range = nullptr;
            if (SUCCEEDED(comp->GetRange(&range)) && range != nullptr) {
                clearRangeDisplayAttribute(ec, pic, range);
                range->SetText(ec, 0, commitW.c_str(),
                               static_cast<LONG>(commitW.size()));
                setSelectionAtRangeEnd(ec, pic, range);
                range->Release();
            }
            comp->EndComposition(ec);
            comp->Release();
            *ppComposition = nullptr;
        } else {
            insertDirectCommitText(ec, pic, commitW);
        }
    }

    // 2. Update or clear active preedit composition
    if (!result.ui.preeditUtf8.empty()) {
        std::wstring preeditW;
        if (!result.ui.preeditSegments.empty()) {
            for (const auto &seg : result.ui.preeditSegments) {
                preeditW += utf8ToWide(seg.textUtf8);
            }
        } else {
            preeditW = utf8ToWide(result.ui.preeditUtf8);
        }

        if (ensureCompositionStarted(ec, pic, compSink, ppComposition)) {
            ITfRange *range = nullptr;
            if (SUCCEEDED((*ppComposition)->GetRange(&range)) &&
                range != nullptr) {
                range->SetText(ec, 0, preeditW.c_str(),
                               static_cast<LONG>(preeditW.size()));

                if (!result.ui.preeditSegments.empty()) {
                    size_t utf16Pos = 0;
                    for (const auto &seg : result.ui.preeditSegments) {
                        const size_t segLen = utf8ToWide(seg.textUtf8).size();
                        if (segLen > 0) {
                            ITfRange *segRange = nullptr;
                            if (SUCCEEDED(range->Clone(&segRange)) &&
                                segRange != nullptr) {
                                segRange->Collapse(ec, TF_ANCHOR_START);
                                LONG shifted = 0;
                                segRange->ShiftEnd(
                                    ec, static_cast<LONG>(utf16Pos + segLen),
                                    &shifted, nullptr);
                                if (utf16Pos > 0) {
                                    segRange->ShiftStart(
                                        ec, static_cast<LONG>(utf16Pos),
                                        &shifted, nullptr);
                                }
                                TfGuidAtom atom = displayAttrs.input;
                                if (seg.kind == PreeditSegmentKind::Target) {
                                    atom = displayAttrs.target;
                                } else if (seg.kind ==
                                               PreeditSegmentKind::Converted ||
                                           seg.kind ==
                                               PreeditSegmentKind::Locked) {
                                    atom = displayAttrs.converted;
                                }
                                setRangeDisplayAttribute(ec, pic, segRange,
                                                         atom);
                                segRange->Release();
                            }
                            utf16Pos += segLen;
                        }
                    }
                } else {
                    setRangeDisplayAttribute(ec, pic, range,
                                             displayAttrs.input);
                }

                // Position caret inside composition when requested
                bool caretPlaced = false;
                if (result.ui.preeditCaretUtf8Offset != std::string::npos &&
                    result.ui.preeditCaretUtf8Offset <=
                        result.ui.preeditUtf8.size()) {
                    const size_t caretUtf16 =
                        utf8ToWide(result.ui.preeditUtf8.substr(
                                       0, result.ui.preeditCaretUtf8Offset))
                            .size();
                    ITfRange *caretRange = nullptr;
                    if (SUCCEEDED(range->Clone(&caretRange)) &&
                        caretRange != nullptr) {
                        caretRange->Collapse(ec, TF_ANCHOR_START);
                        if (caretUtf16 > 0) {
                            LONG shifted = 0;
                            caretRange->ShiftEnd(
                                ec, static_cast<LONG>(caretUtf16), &shifted,
                                nullptr);
                            caretRange->Collapse(ec, TF_ANCHOR_END);
                        }
                        TF_SELECTION sel{};
                        sel.range = caretRange;
                        sel.style.ase = TF_AE_NONE;
                        sel.style.fInterimChar = FALSE;
                        pic->SetSelection(ec, 1, &sel);
                        caretRange->Release();
                        caretPlaced = true;
                    }
                }
                if (!caretPlaced) {
                    setSelectionAtRangeEnd(ec, pic, range);
                }
                range->Release();
            }
        }
    } else if (*ppComposition != nullptr) {
        terminateCompositionInEditSession(ec, pic, ppComposition);
    }

    if (result.ui.showCandidateWindow && outCaretRect != nullptr) {
        RECT rc{};
        const bool has = queryCaretRect(ec, pic, *ppComposition, rc);
        if (has) {
            *outCaretRect = rc;
        }
        if (outHasCaretRect != nullptr) {
            *outHasCaretRect = has;
        }
    }

    return S_OK;
}

} // namespace ez75::tsf
