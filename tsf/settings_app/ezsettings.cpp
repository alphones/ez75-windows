#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <commctrl.h>
#include <commdlg.h>

#include "config_store.h"
#include "learning_sync.h"
#include "resource.h"
#include "utf_util.h"

#include <string>

#pragma comment(linker, "\"/manifestdependency:type='win32' name='Microsoft.Windows.Common-Controls' version='6.0.0.0' processorArchitecture='*' publicKeyToken='6595b64144ccf1df' language='*'\"")

namespace {

using ez75::LearningOrder;
using ez75::RadicalHintMode;
using ez75::SentenceMode;
using ez75::tsf::EzWindowsSettings;
using ez75::tsf::grantAppContainerUserDataAcl;
using ez75::tsf::loadSettings;
using ez75::tsf::resolveLearningPath;
using ez75::tsf::resolveSettingsPath;
using ez75::tsf::resolveUserDataDir;
using ez75::tsf::saveSettings;
using ez75::tsf::syncLoadLearning;
using ez75::tsf::syncSaveLearning;
using ez75::tsf::ToggleKeyMode;
using ez75::tsf::utf8ToWide;

enum CtrlId : int {
    IDC_PAGE_SIZE = 1001,
    IDC_COMMIT_ON_NEXT,
    IDC_LEARNING_MODE,
    IDC_LIVE_PREVIEW,
    IDC_SHOW_NO_MATCH,
    IDC_CONTEXT_RANKING,
    IDC_AUTO_PHRASE,
    IDC_AUTO_PHRASE_THRESHOLD,
    IDC_TEMP_ENGLISH,
    IDC_RADICAL_HINT_MODE,
    IDC_SENTENCE_MODE,
    IDC_TOGGLE_KEY,
    IDC_STATS_LABEL,
    IDC_BTN_IMPORT_TSV,
    IDC_BTN_EXPORT_TSV,
    IDC_BTN_RESET,
    IDC_BTN_APPLY,
    IDC_BTN_OK,
    IDC_BTN_CANCEL,
};

struct AppState {
    HFONT font = nullptr;
    std::string userDataDir;
    std::string settingsPath;
    std::string learningPath;
    EzWindowsSettings settings;

    HWND cbPageSize = nullptr;
    HWND chkCommitOnNext = nullptr;
    HWND cbLearningMode = nullptr;
    HWND chkLivePreview = nullptr;
    HWND chkShowNoMatch = nullptr;
    HWND chkContextRanking = nullptr;
    HWND chkAutoPhrase = nullptr;
    HWND cbAutoThreshold = nullptr;
    HWND chkTempEnglish = nullptr;
    HWND cbRadicalHint = nullptr;
    HWND cbSentenceMode = nullptr;
    HWND cbToggleKey = nullptr;
    HWND lblStats = nullptr;
};

int scaleForDpi(int px, UINT dpi) {
    return MulDiv(px, static_cast<int>(dpi), 96);
}

void enablePerMonitorDpiV2() {
    using FnSetDpiCtx = BOOL(WINAPI *)(DPI_AWARENESS_CONTEXT);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr) {
        auto fn = reinterpret_cast<FnSetDpiCtx>(
            GetProcAddress(user32, "SetProcessDpiAwarenessContext"));
        if (fn != nullptr) {
            fn(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2);
        }
    }
}

UINT getWindowDpiSafe(HWND hwnd) {
    using FnGetDpi = UINT(WINAPI *)(HWND);
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    if (user32 != nullptr) {
        auto fn = reinterpret_cast<FnGetDpi>(
            GetProcAddress(user32, "GetDpiForWindow"));
        if (fn != nullptr) {
            UINT d = fn(hwnd);
            if (d > 0) {
                return d;
            }
        }
    }
    return 96;
}

void setCtrlFont(HWND hwnd, HFONT font) {
    if (hwnd != nullptr && font != nullptr) {
        SendMessageW(hwnd, WM_SETFONT, reinterpret_cast<WPARAM>(font), TRUE);
    }
}

void updateStatsLabel(AppState &st) {
    ez75::EzLearningStore store;
    FILETIME mtime{};
    syncLoadLearning(st.learningPath, store, mtime);
    std::wstring text =
        L"學詞統計：Unigram " + std::to_wstring(store.size()) +
        L" 筆 / Bigram " + std::to_wstring(store.bigramSize()) +
        L" 筆 / 自動新詞 " + std::to_wstring(store.autoPhrases().size()) +
        L" 筆";
    SetWindowTextW(st.lblStats, text.c_str());
}

void applySettingsToUi(AppState &st) {
    const auto &c = st.settings.core;
    SendMessageW(st.cbPageSize, CB_SETCURSEL,
                 static_cast<WPARAM>(c.pageSize - 3), 0);
    SendMessageW(st.chkCommitOnNext, BM_SETCHECK,
                 c.commitOnNextCode ? BST_CHECKED : BST_UNCHECKED, 0);

    int lmIdx = 1;
    if (c.learningMode == LearningOrder::Off) {
        lmIdx = 0;
    } else if (c.learningMode == LearningOrder::Frequency) {
        lmIdx = 2;
    }
    SendMessageW(st.cbLearningMode, CB_SETCURSEL, lmIdx, 0);

    SendMessageW(st.chkLivePreview, BM_SETCHECK,
                 c.livePreview ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st.chkShowNoMatch, BM_SETCHECK,
                 c.showNoMatchHint ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st.chkContextRanking, BM_SETCHECK,
                 c.contextRanking ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st.chkAutoPhrase, BM_SETCHECK,
                 c.autoPhrase ? BST_CHECKED : BST_UNCHECKED, 0);
    SendMessageW(st.cbAutoThreshold, CB_SETCURSEL,
                 static_cast<WPARAM>(c.autoPhraseThreshold - 2), 0);
    SendMessageW(st.chkTempEnglish, BM_SETCHECK,
                 c.tempEnglishMode ? BST_CHECKED : BST_UNCHECKED, 0);

    int rhIdx = 0;
    if (c.radicalHintMode == RadicalHintMode::ReverseLookup) {
        rhIdx = 1;
    } else if (c.radicalHintMode == RadicalHintMode::Always) {
        rhIdx = 2;
    }
    SendMessageW(st.cbRadicalHint, CB_SETCURSEL, rhIdx, 0);

    int smIdx = 1;
    if (c.sentenceMode == SentenceMode::Off) {
        smIdx = 0;
    } else if (c.sentenceMode == SentenceMode::ContinuousStream) {
        smIdx = 2;
    }
    SendMessageW(st.cbSentenceMode, CB_SETCURSEL, smIdx, 0);

    int tkIdx = 0;
    if (st.settings.toggleKey == ToggleKeyMode::Shift) {
        tkIdx = 1;
    } else if (st.settings.toggleKey == ToggleKeyMode::CtrlSpace) {
        tkIdx = 2;
    } else if (st.settings.toggleKey == ToggleKeyMode::None) {
        tkIdx = 3;
    }
    SendMessageW(st.cbToggleKey, CB_SETCURSEL, tkIdx, 0);
}

void readSettingsFromUi(AppState &st) {
    auto &c = st.settings.core;
    LRESULT sel = SendMessageW(st.cbPageSize, CB_GETCURSEL, 0, 0);
    c.pageSize = (sel >= 0 && sel <= 7) ? static_cast<int>(sel + 3) : 10;
    c.commitOnNextCode =
        (SendMessageW(st.chkCommitOnNext, BM_GETCHECK, 0, 0) == BST_CHECKED);

    sel = SendMessageW(st.cbLearningMode, CB_GETCURSEL, 0, 0);
    if (sel == 0) {
        c.learningMode = LearningOrder::Off;
    } else if (sel == 2) {
        c.learningMode = LearningOrder::Frequency;
    } else {
        c.learningMode = LearningOrder::MRU;
    }

    c.livePreview =
        (SendMessageW(st.chkLivePreview, BM_GETCHECK, 0, 0) == BST_CHECKED);
    c.showNoMatchHint =
        (SendMessageW(st.chkShowNoMatch, BM_GETCHECK, 0, 0) == BST_CHECKED);
    c.contextRanking =
        (SendMessageW(st.chkContextRanking, BM_GETCHECK, 0, 0) == BST_CHECKED);
    c.autoPhrase =
        (SendMessageW(st.chkAutoPhrase, BM_GETCHECK, 0, 0) == BST_CHECKED);

    sel = SendMessageW(st.cbAutoThreshold, CB_GETCURSEL, 0, 0);
    c.autoPhraseThreshold =
        (sel >= 0 && sel <= 3) ? static_cast<int>(sel + 2) : 2;
    c.tempEnglishMode =
        (SendMessageW(st.chkTempEnglish, BM_GETCHECK, 0, 0) == BST_CHECKED);

    sel = SendMessageW(st.cbRadicalHint, CB_GETCURSEL, 0, 0);
    if (sel == 1) {
        c.radicalHintMode = RadicalHintMode::ReverseLookup;
    } else if (sel == 2) {
        c.radicalHintMode = RadicalHintMode::Always;
    } else {
        c.radicalHintMode = RadicalHintMode::Off;
    }

    sel = SendMessageW(st.cbSentenceMode, CB_GETCURSEL, 0, 0);
    if (sel == 0) {
        c.sentenceMode = SentenceMode::Off;
    } else if (sel == 2) {
        c.sentenceMode = SentenceMode::ContinuousStream;
    } else {
        c.sentenceMode = SentenceMode::SpacedSentence;
    }

    sel = SendMessageW(st.cbToggleKey, CB_GETCURSEL, 0, 0);
    if (sel == 1) {
        st.settings.toggleKey = ToggleKeyMode::Shift;
    } else if (sel == 2) {
        st.settings.toggleKey = ToggleKeyMode::CtrlSpace;
    } else if (sel == 3) {
        st.settings.toggleKey = ToggleKeyMode::None;
    } else {
        st.settings.toggleKey = ToggleKeyMode::Both;
    }
}

bool saveCurrentSettings(HWND hwnd, AppState &st) {
    readSettingsFromUi(st);
    if (!st.userDataDir.empty()) {
        grantAppContainerUserDataAcl(utf8ToWide(st.userDataDir));
    }
    if (!saveSettings(st.settingsPath, st.settings)) {
        MessageBoxW(hwnd, L"無法儲存設定檔，請確認目錄權限。",
                    L"輕鬆輸入法2027 設定", MB_ICONERROR | MB_OK);
        return false;
    }
    return true;
}

void doImportTsv(HWND hwnd, AppState &st) {
    wchar_t fileBuf[MAX_PATH]{};
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"TSV 學詞檔 (*.tsv)\0*.tsv\0所有檔案 (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = L"匯入 ez75-learning.tsv";
    if (!GetOpenFileNameW(&ofn)) {
        return;
    }

    ez75::EzLearningStore imported;
    const std::string srcUtf8 = ez75::tsf::wideToUtf8(fileBuf);
    if (!imported.load(srcUtf8)) {
        MessageBoxW(hwnd, L"讀取匯入檔案失敗。", L"輕鬆輸入法2027 設定",
                    MB_ICONERROR | MB_OK);
        return;
    }

    ez75::EzLearningStore current;
    FILETIME mtime{};
    syncLoadLearning(st.learningPath, current, mtime);
    current.mergeFrom(imported);
    if (!syncSaveLearning(st.learningPath, current, mtime)) {
        MessageBoxW(hwnd, L"合併寫入學詞檔失敗。", L"輕鬆輸入法2027 設定",
                    MB_ICONERROR | MB_OK);
        return;
    }
    updateStatsLabel(st);
    MessageBoxW(hwnd, L"學詞檔已合併匯入完成。", L"輕鬆輸入法2027 設定",
                MB_ICONINFORMATION | MB_OK);
}

void doExportTsv(HWND hwnd, AppState &st) {
    wchar_t fileBuf[MAX_PATH] = L"ez75-learning.tsv";
    OPENFILENAMEW ofn{};
    ofn.lStructSize = sizeof(ofn);
    ofn.hwndOwner = hwnd;
    ofn.lpstrFilter = L"TSV 學詞檔 (*.tsv)\0*.tsv\0所有檔案 (*.*)\0*.*\0";
    ofn.lpstrFile = fileBuf;
    ofn.nMaxFile = MAX_PATH;
    ofn.lpstrDefExt = L"tsv";
    ofn.Flags = OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST;
    ofn.lpstrTitle = L"匯出 ez75-learning.tsv";
    if (!GetSaveFileNameW(&ofn)) {
        return;
    }

    ez75::EzLearningStore current;
    FILETIME mtime{};
    syncLoadLearning(st.learningPath, current, mtime);
    const std::string dstUtf8 = ez75::tsf::wideToUtf8(fileBuf);
    if (!current.writeTsvFile(dstUtf8)) {
        MessageBoxW(hwnd, L"匯出學詞檔失敗。", L"輕鬆輸入法2027 設定",
                    MB_ICONERROR | MB_OK);
        return;
    }
    MessageBoxW(hwnd, L"學詞檔已匯出完成。", L"輕鬆輸入法2027 設定",
                MB_ICONINFORMATION | MB_OK);
}

void createControls(HWND hwnd, AppState &st, HINSTANCE hInst) {
    const UINT dpi = getWindowDpiSafe(hwnd);
    auto S = [dpi](int v) { return scaleForDpi(v, dpi); };

    st.font = CreateFontW(-S(14), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
                          DEFAULT_CHARSET, OUT_DEFAULT_PRECIS,
                          CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY,
                          DEFAULT_PITCH | FF_SWISS, L"Microsoft JhengHei UI");

    auto makeLabel = [&](const wchar_t *text, int x, int y, int w, int h,
                         int id = -1) -> HWND {
        HWND ctrl = CreateWindowExW(
            0, L"STATIC", text, WS_CHILD | WS_VISIBLE | SS_LEFT, S(x), S(y),
            S(w), S(h), hwnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)),
            hInst, nullptr);
        setCtrlFont(ctrl, st.font);
        return ctrl;
    };
    auto makeCheck = [&](const wchar_t *text, int x, int y, int w,
                         int id) -> HWND {
        HWND ctrl = CreateWindowExW(
            0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
            S(x), S(y), S(w), S(24), hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        setCtrlFont(ctrl, st.font);
        return ctrl;
    };
    auto makeCombo = [&](int x, int y, int w, int id) -> HWND {
        HWND ctrl = CreateWindowExW(
            0, L"COMBOBOX", L"",
            WS_CHILD | WS_VISIBLE | WS_TABSTOP | CBS_DROPDOWNLIST | WS_VSCROLL,
            S(x), S(y), S(w), S(160), hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        setCtrlFont(ctrl, st.font);
        return ctrl;
    };
    auto makeBtn = [&](const wchar_t *text, int x, int y, int w, int h,
                       int id) -> HWND {
        HWND ctrl = CreateWindowExW(
            0, L"BUTTON", text, WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_PUSHBUTTON,
            S(x), S(y), S(w), S(h), hwnd,
            reinterpret_cast<HMENU>(static_cast<INT_PTR>(id)), hInst, nullptr);
        setCtrlFont(ctrl, st.font);
        return ctrl;
    };

    int y = 18;
    makeLabel(L"每頁候選字數 (PageSize)：", 20, y + 3, 210, 22);
    st.cbPageSize = makeCombo(240, y, 220, IDC_PAGE_SIZE);
    for (int i = 3; i <= 10; ++i) {
        std::wstring s = std::to_wstring(i);
        SendMessageW(st.cbPageSize, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(s.c_str()));
    }

    y += 32;
    makeLabel(L"動態學詞排序模式：", 20, y + 3, 210, 22);
    st.cbLearningMode = makeCombo(240, y, 220, IDC_LEARNING_MODE);
    SendMessageW(st.cbLearningMode, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"關閉 (Off)"));
    SendMessageW(st.cbLearningMode, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"最近使用優先 (MRU)"));
    SendMessageW(st.cbLearningMode, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"詞頻優先 (Frequency)"));

    y += 32;
    makeLabel(L"自動學新詞觸發門檻：", 20, y + 3, 210, 22);
    st.cbAutoThreshold = makeCombo(240, y, 220, IDC_AUTO_PHRASE_THRESHOLD);
    for (int i = 2; i <= 5; ++i) {
        std::wstring s = std::to_wstring(i) + L" 次";
        SendMessageW(st.cbAutoThreshold, CB_ADDSTRING, 0,
                     reinterpret_cast<LPARAM>(s.c_str()));
    }

    y += 32;
    makeLabel(L"字根反查提示模式：", 20, y + 3, 210, 22);
    st.cbRadicalHint = makeCombo(240, y, 220, IDC_RADICAL_HINT_MODE);
    SendMessageW(st.cbRadicalHint, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"關閉 (預設)"));
    SendMessageW(st.cbRadicalHint, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"僅 \\ 注音反查時顯示"));
    SendMessageW(st.cbRadicalHint, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"一律顯示 (Always)"));

    y += 32;
    makeLabel(L"連續整句猜字模式：", 20, y + 3, 210, 22);
    st.cbSentenceMode = makeCombo(240, y, 220, IDC_SENTENCE_MODE);
    SendMessageW(st.cbSentenceMode, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"關閉（經典逐字詞模式）"));
    SendMessageW(st.cbSentenceMode, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"空白分段整句（預設，支援縮寫詞）"));
    SendMessageW(st.cbSentenceMode, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"無空白連續流（手機式連打）"));

    y += 32;
    makeLabel(L"中／英切換快捷鍵：", 20, y + 3, 210, 22);
    st.cbToggleKey = makeCombo(240, y, 220, IDC_TOGGLE_KEY);
    SendMessageW(st.cbToggleKey, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"左 Shift 單擊 與 Ctrl+Space"));
    SendMessageW(st.cbToggleKey, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"僅左 Shift 單擊"));
    SendMessageW(st.cbToggleKey, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"僅 Ctrl+Space"));
    SendMessageW(st.cbToggleKey, CB_ADDSTRING, 0,
                 reinterpret_cast<LPARAM>(L"停用"));

    y += 38;
    st.chkCommitOnNext =
        makeCheck(L"選字時續打字根自動頂字上屏", 20, y, 420, IDC_COMMIT_ON_NEXT);
    y += 28;
    st.chkLivePreview =
        makeCheck(L"輸入字根時即時顯示候選預覽 (LivePreview)", 20, y, 420,
                  IDC_LIVE_PREVIEW);
    y += 28;
    st.chkShowNoMatch =
        makeCheck(L"無符合字詞時顯示提示", 20, y, 420, IDC_SHOW_NO_MATCH);
    y += 28;
    st.chkContextRanking =
        makeCheck(L"啟用上下文關聯排序 (Bigram)", 20, y, 420,
                  IDC_CONTEXT_RANKING);
    y += 28;
    st.chkAutoPhrase =
        makeCheck(L"自動學習連續輸入的新詞 (2–4 字)", 20, y, 420,
                  IDC_AUTO_PHRASE);
    y += 28;
    st.chkTempEnglish =
        makeCheck(L"大寫字母啟動臨時英文混打模式", 20, y, 420,
                  IDC_TEMP_ENGLISH);

    y += 36;
    st.lblStats = makeLabel(L"學詞統計：讀取中...", 20, y, 440, 22,
                            IDC_STATS_LABEL);

    y += 28;
    makeBtn(L"匯入 TSV...", 20, y, 120, 30, IDC_BTN_IMPORT_TSV);
    makeBtn(L"匯出 TSV...", 150, y, 120, 30, IDC_BTN_EXPORT_TSV);
    makeBtn(L"重設預設值", 340, y, 120, 30, IDC_BTN_RESET);

    y += 46;
    makeBtn(L"確定", 180, y, 88, 30, IDC_BTN_OK);
    makeBtn(L"取消", 276, y, 88, 30, IDC_BTN_CANCEL);
    makeBtn(L"套用", 372, y, 88, 30, IDC_BTN_APPLY);

    applySettingsToUi(st);
    updateStatsLabel(st);
}

LRESULT CALLBACK wndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
    auto *st = reinterpret_cast<AppState *>(
        GetWindowLongPtrW(hwnd, GWLP_USERDATA));

    switch (msg) {
    case WM_NCCREATE: {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        st = static_cast<AppState *>(cs->lpCreateParams);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(st));
        return TRUE;
    }
    case WM_CREATE: {
        auto *cs = reinterpret_cast<CREATESTRUCTW *>(lParam);
        if (st != nullptr) {
            createControls(hwnd, *st, cs->hInstance);
        }
        return 0;
    }
    case WM_COMMAND: {
        if (st == nullptr) {
            break;
        }
        switch (LOWORD(wParam)) {
        case IDC_BTN_IMPORT_TSV:
            doImportTsv(hwnd, *st);
            return 0;
        case IDC_BTN_EXPORT_TSV:
            doExportTsv(hwnd, *st);
            return 0;
        case IDC_BTN_RESET:
            st->settings = EzWindowsSettings{};
            applySettingsToUi(*st);
            return 0;
        case IDC_BTN_APPLY:
            saveCurrentSettings(hwnd, *st);
            return 0;
        case IDC_BTN_OK:
            if (saveCurrentSettings(hwnd, *st)) {
                DestroyWindow(hwnd);
            }
            return 0;
        case IDC_BTN_CANCEL:
            DestroyWindow(hwnd);
            return 0;
        default:
            break;
        }
        break;
    }
    case WM_DESTROY:
        if (st != nullptr && st->font != nullptr) {
            DeleteObject(st->font);
            st->font = nullptr;
        }
        PostQuitMessage(0);
        return 0;
    default:
        break;
    }
    return DefWindowProcW(hwnd, msg, wParam, lParam);
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow) {
    enablePerMonitorDpiV2();

    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_STANDARD_CLASSES;
    InitCommonControlsEx(&icc);

    AppState state;
    state.userDataDir = resolveUserDataDir();
    state.settingsPath = resolveSettingsPath();
    state.learningPath = resolveLearningPath();
    loadSettings(state.settingsPath, state.settings);

    const wchar_t kClassName[] = L"Ez75SettingsWindowClass";
    WNDCLASSEXW wc{};
    wc.cbSize = sizeof(wc);
    wc.lpfnWndProc = wndProc;
    wc.hInstance = hInstance;
    wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
    wc.hIcon = static_cast<HICON>(LoadImageW(
        hInstance, MAKEINTRESOURCEW(IDI_EZ75_ICON), IMAGE_ICON, 0, 0,
        LR_DEFAULTSIZE | LR_SHARED));
    wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_WINDOW + 1);
    wc.lpszClassName = kClassName;
    if (RegisterClassExW(&wc) == 0) {
        return 1;
    }

    const UINT dpi = GetDpiForSystem();
    const int winW = scaleForDpi(496, dpi);
    const int winH = scaleForDpi(557, dpi);

    HWND hwnd = CreateWindowExW(
        0, kClassName, L"輕鬆輸入法2027 — 設定",
        WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX,
        CW_USEDEFAULT, CW_USEDEFAULT, winW, winH, nullptr, nullptr, hInstance,
        &state);
    if (hwnd == nullptr) {
        return 1;
    }

    ShowWindow(hwnd, nCmdShow);
    UpdateWindow(hwnd);

    MSG msg{};
    while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
        if (!IsDialogMessageW(hwnd, &msg)) {
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
    }
    return static_cast<int>(msg.wParam);
}
