# Windows 版分期開發路線圖（`ROADMAP.md`）

本文件將 **輕鬆輸入法2027（Windows TSF 版）** 的開發拆分為五個可獨立驗證的里程碑（M0–M4），建議嚴格依序推進。

---

## M0：字典編譯器、無頭狀態機與核心測試（不碰 COM / UI）

### 交付項目
1. `tools/build_ezdict.py`（或 C++ `ezdict_compiler`）：將 [data/ez75-main.txt.gz](../data/ez75-main.txt.gz) 與 [data/ez75-zhuyin.txt.gz](../data/ez75-zhuyin.txt.gz) 編譯為 `ez75-main.ezdict` 與 `ez75-zhuyin.ezdict`。
2. `core/ezdict.h / .cpp`：跨平台唯讀檔案映射載入器（Windows 使用 `CreateFileMappingW` / `MapViewOfFile`，POSIX 測試可使用 `mmap` 或檔案緩衝）。
3. `core/ezengine_core.h / .cpp`：抽離自 `ez75-fcitx5` 的 `EzCoreEngine`（完整實作 `IDLE` / `CODING` / `SHOWING` / `ENGLISH` 四態、10 項設定、延遲載入注音、動態以詞定字、字根提示）。
4. `tests/test_dict.cpp` 與 `tests/test_engine.cpp`。

### 驗收標準
- `ctest` 全部通過（包含原有 `test_learning`、`test_radical` 與新增測試）。
- 驗證同碼字頻順序與 `ez75-fcitx5` 一致（例如單字與高頻詞首位順序不變）。
- 驗證動態以詞定字、`\` 注音反查、大寫臨時英文混打、續打頂字上屏、翻頁循環與自動學詞門檻邏輯。

---

## M1：最小可打字 TSF COM DLL（`eztsf.dll`）

### 交付項目
1. `tsf/` 骨架：`DllMain`、`IClassFactory`、`DllRegisterServer` / `DllUnregisterServer`（x64 + x86）。
2. `ITfTextInputProcessorEx`、`ITfThreadMgrEventSink`、`ITfKeyEventSink`、`ITfCompositionSink`、`ITfEditSession`、`ITfDisplayAttributeProvider`。
3. 正確將 `WM_KEYDOWN` 轉為 `EzKeyEvent`，在應用程式內顯示組字 Preedit 並完成上屏。

### 驗收標準
- 管理員權限執行 `regsvr32 eztsf.dll` 後，於 Windows「設定 → 時間與語言 → 語言與區域 → 中文(繁體，台灣)」可見「輕鬆輸入法2027」。
- 在 **記事本（Notepad）**、**Edge 瀏覽器**、**VS Code** 中能正常輸入字根組字、按空白鍵／Enter 上屏，且 `Ctrl+C`/`Ctrl+V`/`Alt+Tab` 快捷鍵不受影響。

---

## M2：Direct2D 候選視窗、游標定位與語言列

### 交付項目
1. `tsf/candidate_window.cpp`：無焦點懸浮視窗（`WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST`），Direct2D + DirectWrite 繪製：
   - 支援 `PageSize`（3–10）與選字標籤 `1`–`9`, `0`
   - 高亮當前選中項目、頁數指示（如 `1/3`）
   - 底部提示列（`英文模式`、`無符合字詞`、`formatRadicalHint` 字根提示）
   - 滑鼠點擊候選項目上屏
2. `ITfContextView::GetTextExt` 游標追蹤、多螢幕邊界翻轉與 Per-Monitor DPI v2 縮放。
3. `ITfLangBarItemButton` 語言列圖示（`tools/build_ico.py` 由 `icons/hicolor/` 生成多尺寸 `.ico`）。

### 驗收標準
- 在雙螢幕不同 DPI（例如 100% 與 150%）間拖曳視窗打字，候選窗位置與字體大小正確無模糊、不截斷。
- 在螢幕最底部或最右側打字時，候選窗自動翻轉到游標上方或向左靠齊。
- 支援 `Space` / `PageDown` / `PageUp` 循環翻頁、`Tab` / 方向鍵移動游標、`Alt+數字` 快速選字、滑鼠點選。

---

## M3：持久化設定介面、多行程學詞同步與 AppContainer 支援

### 交付項目
1. 設定存取層（`%LOCALAPPDATA%\Ez75\settings.json`）與 `ezsettings.exe` GUI 設定工具（完整涵蓋 10 項設定 + Windows 中英切換鍵設定）。
2. `ez75-learning.tsv` 寫入防護：Named Mutex + 時間戳合併寫入 + `MoveFileExW` 原子替換，支援讀取 Linux 匯入的 TSV 檔。
3. AppContainer / UWP 權限方案（`ALL APPLICATION PACKAGES` 讀取字典權限 + IPC Helper 或權限配置）實測通過。

### 驗收標準
- 在 **Windows Terminal**、**新版記事本**、**Microsoft Edge** 與 **UWP 應用程式**中皆可正常選字與儲存學詞紀錄，重開機或切換軟體後學詞順序與自動新詞持續生效。
- 將 Linux 產出的 `ez75-learning.tsv` 複製至 `%LOCALAPPDATA%\Ez75\ez75-learning.tsv` 可立即載入生效。

---

## M4：雙架構安裝包與發佈驗證

### 交付項目
1. GitHub Actions CI（`windows-latest`）：自動建置 `x64` 與 `x86` Release DLL、編譯 `.ezdict` 並執行 `ctest`。
2. `tools/installer/`（Inno Setup 或 WiX MSI）：
   - 自動安裝字典與兩套架構 DLL
   - 自動處理舊版 DLL 佔用重新命名升級
   - 提供完整解除安裝（保留 `%LOCALAPPDATA%\Ez75\ez75-learning.tsv`）
3. 產出可發佈安裝檔、免安裝壓縮檔與 `SHA256SUMS`，並於推送 `v*` tag 時自動發佈至 [GitHub Releases](https://github.com/alphones/ez75-windows/releases)。

### 驗收標準
- 於乾淨的 Windows 10（22H2）與 Windows 11（24H2）虛擬機實測「安裝 → 打字／選字／學詞 → 升級覆蓋安裝 → 解除安裝」全程無報錯且無需強迫重新開機（或提示明確）。
