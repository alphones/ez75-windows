# Windows TSF 系統架構設計（`ARCHITECTURE_WINDOWS.md`）

本文件定義如何將純標準 C++17 核心（`ezcore`）封裝為 **Windows 10 / 11 Text Services Framework (TSF)** 輸入法服務，並詳述介面解耦、Direct2D UI、AppContainer 沙盒權限與多行程檔案同步等關鍵工程實作。

---

## 1. 整體分層架構

```mermaid
flowchart TD
    APP["Windows 應用程式<br/>(Win32 / Electron / Edge / UWP / Windows Terminal)"]
    TSF_MGR["Windows TSF Manager<br/>(msctf.dll)"]
    DLL["eztsf.dll (COM In-Proc Server, x64 + x86)<br/>ITfTextInputProcessorEx / ITfKeyEventSink / ITfEditSession"]
    UI["CandidateWindow & LangBar<br/>(Direct2D / DirectWrite / WS_EX_NOACTIVATE)"]
    CORE_ENG["EzCoreEngine (純 C++17 狀態機與查詢協調層)"]
    CORE["ezcore (core/ezlearning.* + core/ezradical.*)"]
    DICT["EzDictionary<br/>(MapViewOfFile 唯讀 .ezdict)"]
    DATA["%ProgramFiles%\Ez75\data\*.ezdict<br/>(ALL APPLICATION PACKAGES 可讀)"]
    USER["%LOCALAPPDATA%\Ez75\ez75-learning.tsv<br/>& settings.json"]

    APP <--> TSF_MGR
    TSF_MGR <--> DLL
    DLL --> UI
    DLL --> CORE_ENG
    CORE_ENG --> CORE
    CORE_ENG --> DICT
    DICT -. "唯讀記憶體映射" .-> DATA
    CORE_ENG <--> USER
```

### 為何採用 TSF 而非 IMM32？
- IMM32 自 Windows 8/10 起已不再支援 UWP、Windows Terminal、新版 Settings 與 Store 應用程式，且在高 DPI / 跨位元組（x64/x86）整合下限制極多。
- TSF 是 Windows 10/11 唯一官方標準輸入法架構，支援：
  - `ITfContextView::GetTextExt()` 取得精準光標座標
  - Win32 傳統桌面程式與 UWP / Immersive AppContainer 程式
  - Windows 10/11 工作列輸入法指示器（Tray / Language Bar）

---

## 2. 關鍵解耦設計：`EzCoreEngine` 抽象層

為了避免商業邏輯與複雜的 COM / `ITfEditSession` 糾纏，**強烈建議先在 `core/` 建立不依賴 `<windows.h>` 與 `<msctf.h>` 的 `EzCoreEngine`**：

### 建議介面契約

```cpp
namespace ez75 {

struct EzConfigData {
    int pageSize = 10;                  // 3..10
    bool commitOnNextCode = true;
    LearningOrder learningMode = LearningOrder::MRU;
    bool livePreview = false;
    bool showNoMatchHint = true;
    bool contextRanking = true;
    bool autoPhrase = true;
    int autoPhraseThreshold = 2;        // 2..5
    bool tempEnglishMode = true;
    RadicalHintMode radicalHintMode = RadicalHintMode::Off;
};

struct EzKeyEvent {
    enum class SpecialKey {
        None, Space, Enter, BackSpace, Escape, Tab,
        Left, Right, Up, Down, PageUp, PageDown
    };
    uint32_t unicode = 0;               // 已正規化撇號之字元（無修飾鍵時）
    SpecialKey special = SpecialKey::None;
    bool shift = false;
    bool ctrl = false;
    bool alt = false;
    bool win = false;
    int numpadDigit = -1;               // Numpad 0..9 -> 對應 9 或 0..8，無則 -1
};

struct EzCandidateItem {
    std::string word;                   // 顯示與上屏文字（UTF-8）
    std::string suffixCode;             // 若 code != 查詢碼時的附註碼
};

struct EzUiSnapshot {
    EzMode mode = EzMode::IDLE;
    std::string preeditUtf8;            // 顯示於應用程式內的組字字串
    bool showCandidateWindow = false;
    std::vector<EzCandidateItem> pageItems; // 當前頁候選（含頁碼、游標）
    size_t currentPage = 0;
    size_t totalPages = 1;
    size_t cursorInPage = 0;
    std::string auxDownUtf8;            // 底部提示（英文模式 / 無符合 / 字根提示）
};

struct EzProcessResult {
    bool handled = false;               // true = 吃掉按鍵；false = 放行給系統
    std::string commitUtf8;             // 非空時需送出文字給應用程式
    bool uiDirty = false;
    EzUiSnapshot ui;
};

} // namespace ez75
```

### 此架構的好處
1. `tsf/` 的 `OnKeyDown` 只需要做一件事：**把 `WPARAM`/`LPARAM` 轉成 `EzKeyEvent` → 呼叫 `EzCoreEngine::handleKeyEvent()` → 透過 `ITfEditSession` 寫入 `commitUtf8` / `preeditUtf8`，並更新 `CandidateWindow`**。
2. 全部狀態轉移、滑鼠點擊 `selectCandidateAt(pageIndex)`、焦點切換 `reset()` 都可以在 Windows 或 Linux 上以純 CTest 驗證，無需啟動 Notepad 才能測試邏輯。

---

## 3. Windows TSF COM 生命週期與註冊規格

### 3.1 COM 伺服器實作介面

| 介面 | 用途 |
| :--- | :--- |
| `DllMain` / `DllGetClassObject` / `DllCanUnloadNow` | In-Process COM Server 標準進入點（必須實作執行緒安全引用計數） |
| `DllRegisterServer` / `DllUnregisterServer` | 寫入 `HKCR\CLSID\{...}`（`InprocServer32` `ThreadingModel=Apartment`），並透過 `ITfInputProcessorProfileMgr::RegisterProfile` 註冊 `zh-TW` Profile |
| `ITfTextInputProcessorEx` | `ActivateEx` / `Deactivate`（初始化與釋放 Sink、LangBar、候選窗） |
| `ITfThreadMgrEventSink` | 監聽焦點視窗切換（`OnSetFocus`），切換應用程式時確保狀態清潔與學詞存檔 |
| `ITfKeyEventSink` | `OnTestKeyDown` / `OnKeyDown` / `OnTestKeyUp` / `OnKeyUp` / `OnPreservedKey` |
| `ITfCompositionSink` | `OnCompositionTerminated`（當應用程式強制中斷組字時，重置 `EzCoreEngine` 並避免殘留文字） |
| `ITfEditSession` | TSF 規定**所有文件讀寫（插入組字、上屏、查詢 `GetTextExt`）必須於非同步或同步 `DoEditSession` 內執行** |
| `ITfDisplayAttributeProvider` | 提供組字底線樣式（虛線底線） |
| `ITfLangBarItemButton` | 系統列圖示點擊（切換中英 / 開啟設定 / 關於） |

### 3.2 TSF 類別（Category）註冊

註冊時除 `GUID_TFCAT_TIP_KEYBOARD` 外，**必須註冊以下類別**才能在 Windows 10/11 現代應用與系統列正常運作：
- `GUID_TFCAT_TIPCAP_SECUREMODE`
- `GUID_TFCAT_TIPCAP_UIELEMENTENABLED`
- `GUID_TFCAT_TIPCAP_INPUTMODECOMPARTMENT`
- `GUID_TFCAT_TIPCAP_COMLESS`
- `GUID_TFCAT_TIPCAP_IMMERSIVESUPPORT`（**UWP / Windows Terminal / Edge 必需**）
- `GUID_TFCAT_TIPCAP_SYSTRAYSUPPORT`（**工作列語言圖示必需**）

### 3.3 雙架構部署（x64 + x86）
Windows 64 位元系統上仍有大量 32 位元（x86 WOW64）軟體。
- 安裝包必須同時編譯與註冊：
  - `%ProgramFiles%\Ez75\x64\eztsf.dll` → 使用 64 位元 `regsvr32` 註冊
  - `%ProgramFiles%\Ez75\x86\eztsf.dll` → 使用 `SysWOW64\regsvr32` 註冊
- 兩者共用同一個 `CLSID`、`GUID_PROFILE` 與 `%ProgramFiles%\Ez75\data\*.ezdict`。

---

## 4. 候選視窗與 DPI 繪製（`CandidateWindow`）

### 4.1 視窗樣式與焦點隔離
- 建立視窗旗標：`WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST | WS_EX_LAYERED`（或 DComp）。
- **絕對不可搶奪目標視窗焦點**：所有選字、翻頁都由 `ITfKeyEventSink` 接收；視窗僅支援滑鼠 `WM_LBUTTONDOWN` 選字（回傳 `MA_NOACTIVATE` 於 `WM_MOUSEACTIVATE`），點擊後透過預先保留的 `ITfContext` 觸發 `onCandidateCommitted`。

### 4.2 光標位置定位與多螢幕邊界修正
1. 在 `ITfEditSession::DoEditSession()` 內呼叫 `ITfContextView::GetTextExt(ec, range, &rc, &clipped)` 取得組字區（或插入點）的螢幕像素座標 `RECT`。
2. 搭配 `MonitorFromRect(&rc, MONITOR_DEFAULTTONEAREST)` 與 `GetMonitorInfoW()` 取得當前螢幕的 `rcWork`（排除工作列區域）。
3. 預設於游標下方顯示候選窗；若下方空間不足（超出 `rcWork.bottom`），自動翻轉顯示於游標上方（`rc.top - windowHeight`）；右側超出則向左貼齊 `rcWork.right`。
4. **Per-Monitor DPI v2**：依目標螢幕 DPI（`GetDpiForWindow` / `GetDpiForMonitor`）動態縮放字體大小（建議正體中文選用 `Microsoft JhengHei UI` / 微軟正黑體，圓角、間距與陰影等比例縮放）。

---

## 5. Windows 專屬工程坑點與解法

### 5.1 AppContainer / UWP 沙盒權限（極關鍵）
TSF DLL 是以「目標應用程式的身份」被載入的。當使用者在 Edge、Windows Terminal、微軟市集 App 中打字時，程式運行在 **AppContainer（Low Integrity / 受限 ACL）** 下：
1. **唯讀字典目錄（`%ProgramFiles%\Ez75\data\`）**：
   - 安裝程式必須明確對該目錄授予 **`ALL APPLICATION PACKAGES`（SID `S-1-15-2-1`）讀取與執行權限**，否則 UWP App 內的 `CreateFileW` / `CreateFileMappingW` 會回傳 `ERROR_ACCESS_DENIED`。
2. **使用者可寫入資料目錄（`%LOCALAPPDATA%\Ez75\`）**：
   - AppContainer 行程無法直接寫入標準 `%LOCALAPPDATA%`。
   - **短期方案**：於安裝時調整 `%LOCALAPPDATA%\Ez75\` ACL 允許 `ALL APPLICATION PACKAGES` 寫入（需注意安全風險評估）。
   - **長期推薦方案（M3/M4）**：實作輕量背景使用者工作階段進程（`ez75-helper.exe`，或 Named Pipe / Local RPC Server），由 TSF DLL 在權限受限時透過 Named Pipe 通知正常權限進程讀寫 `ez75-learning.tsv` 與設定檔。

### 5.2 多行程並行寫入與檔案鎖定
因為每個開啟中的應用程式都會各自載入一份 `eztsf.dll`，如果使用者同時在 Chrome 和 Word 打字，兩個行程都可能更新 `ez75-learning.tsv`：
- **原子替換**：Windows 上禁止對開啟中檔案直接覆蓋，必須先寫 `ez75-learning.tsv.tmp.<pid>`，再用 `MoveFileExW(tmp, target, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)`。
- **跨行程衝突防護**：搭配 Named Mutex（`Local\Ez75LearningMutex`），在寫入前檢查目標檔案的最後修改時間（`FILETIME`）；若發現已被其他行程更新，先重新讀取合併再原子寫出，避免後關閉的視窗覆蓋較新的學詞紀錄。

### 5.3 UTF-8（`ezcore`）與 UTF-16（Win32/TSF）轉換
- `ezcore` 內部全面使用 UTF-8 `std::string`。
- Windows 檔案路徑請務必以 `MultiByteToWideChar(CP_UTF8, ...)` 轉為 `std::wstring`，並以 `std::filesystem::path(wideStr)` 傳遞給 `EzLearningStore::load/save`（或確保檔案開啟支援寬字元路徑，避免 Windows 使用者名稱含中文字元時開檔失敗）。
- `ITfInsertAtSelection::InsertTextAtSelection` 與 DirectWrite 文字繪製皆使用 UTF-16 `wchar_t`，僅在 `tsf/` 邊界進行 `UTF-8 <-> UTF-16` 轉換。

### 5.4 按鍵轉換（`VK_*` → `EzKeyEvent`）
- 在 `OnKeyDown(ITfContext *pic, WPARAM wParam, LPARAM lParam, BOOL *pfEaten)` 中：
  - 檢查 `GetKeyState(VK_CONTROL)`、`GetKeyState(VK_MENU)`、`VK_LWIN`/`VK_RWIN`。
  - **禁止使用會改變鍵盤狀態的函式**，呼叫 `ToUnicodeEx(..., flags = 1 << 2 /* Windows 10 1604+ 不破壞 dead-key 狀態 */)` 取得實際對應字元（支援區分大小寫、Shift 符號、以及各種鍵盤配置）。
  - 獨立偵測數字鍵盤 `VK_NUMPAD0`–`VK_NUMPAD9` 傳入 `numpadDigit`，確保在 `SHOWING` 與 `Alt+Numpad` 行為與 Linux 完全一致。

### 5.5 升級安裝與檔案鎖定處理
在 Windows 上更新已安裝的輸入法時，舊版 `eztsf.dll` 可能正被 `explorer.exe` 或其他常駐程式鎖定而無法直接覆蓋：
- 安裝程式（Inno Setup / MSI）於升級前應先將舊版 DLL 重新命名為 `eztsf.dll.old.<timestamp>`（Windows 允許重新命名被載入中的 DLL），再複製新版 DLL；並將舊檔標記 `MoveFileExW(..., NULL, MOVEFILE_DELAY_UNTIL_REBOOT)` 於下次重開機自動清理。
