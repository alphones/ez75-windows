# HANDOFF — 輕鬆輸入法 2027 Windows 版（`ez75-windows`）

本文件為 Windows 開發端（包含 AI 開發工具與工程師）的接手入口，說明本專案目前已就緒的資產、絕對不可違反的設計不變量，以及建議的開發啟動步驟。

---

## 1. 建議閱讀順序

1. 本文件（[HANDOFF.md](HANDOFF.md)）
2. [docs/FUNCTIONAL_SPEC.md](docs/FUNCTIONAL_SPEC.md) — 與 Linux `ez75-fcitx5` 100% 對齊的行為規格
3. [docs/ARCHITECTURE_WINDOWS.md](docs/ARCHITECTURE_WINDOWS.md) — Windows TSF COM 分層架構與系統級坑點
4. [docs/DICTIONARY_SPEC.md](docs/DICTIONARY_SPEC.md) — `.txt.gz` 來源與建議的 `.ezdict` 記憶體映射二進位格式
5. [docs/ROADMAP.md](docs/ROADMAP.md) — 分階段里程碑（M0 → M4）與驗收標準

---

## 2. 已就緒資產清單（勿重複造輪子）

| 資產 | 路徑 | 狀態 |
| :--- | :--- | :--- |
| 學詞與排序核心 | [core/ezlearning.h](core/ezlearning.h)、[core/ezlearning.cpp](core/ezlearning.cpp) | **已驗證可編譯**（命名空間已改為 `ez75`，零外部依賴） |
| 字根／注音／提示核心 | [core/ezradical.h](core/ezradical.h)、[core/ezradical.cpp](core/ezradical.cpp) | **已驗證可編譯**（命名空間已改為 `ez75`，零外部依賴） |
| 核心單元測試 | [tests/test_learning.cpp](tests/test_learning.cpp)、[tests/test_radical.cpp](tests/test_radical.cpp) | **CTest 2/2 通過** |
| 主字典來源 | [data/ez75-main.txt.gz](data/ez75-main.txt.gz) | **265,811 筆**（保留原裝輕鬆字頻順序，共 265,814 行） |
| 注音反查字典來源 | [data/ez75-zhuyin.txt.gz](data/ez75-zhuyin.txt.gz) | **37,377 筆**（大千式注音單字反查，共 37,380 行） |
| 現代詞彙補充表 | [data/ez75-modern-extra.txt](data/ez75-modern-extra.txt) | **155 詞 / 193 筆** |
| 圖示資產 | `icons/hicolor/{16,22,24,48,64}x*/apps/fcitx-easy-large.png` | 可直接轉為 `.ico` 或 PNG 資源 |

> **來源版本基準**：上述檔案與規格完整對齊 Linux 倉庫 `alphones/ez75-fcitx5` 的 `main` 分支（commit `f05113a`）。

---

## 3. 不可破壞的設計不變量（Invariants）

實作 Windows 版本時，以下規則**絕對不可更改**：

1. **禁止重新依字典序排序主字典**：
   [data/ez75-main.txt.gz](data/ez75-main.txt.gz) 內的同碼條目順序已經過原裝輕鬆字頻還原（對應原本第 1–N 順位）；編譯 `.ezdict` 時必須嚴格保留同碼內的原始出現順序（作為 `dictIndex`）。
2. **禁止誤刪 `/` 筆劃碼與 3 碼符號碼**：
   字典中長度 ≥ 4 且 `/` 開頭尾碼為數字的 2,338 筆（如 `/'a5 旨`），以及長度為 3 的 27 筆符號／筆劃碼（如 `->1`~`->9`、`m>1`~`m>9`、`/m2`）皆為正規編碼，不可當作冗餘切字移除。
3. **保留動態以詞定字 Fallback**：
   主字典已移除 48 萬筆靜態冗餘切字；查詢無結果時，必須保留透過 `ez75::phraseSlicePrefixes()` + `ez75::utf8CharAt()` 的動態以詞定字查詢邏輯。
4. **保留極簡候選窗預設**：
   `RadicalHintMode` 預設必須為 `Off`；`\` 注音反查單字候選旁**不可**額外內嵌 `[code]` 標記（僅於 `RadicalHintMode` 開啟時在底部提示列顯示）。
5. **保持 `ez75-learning.tsv` 跨平台 100% 相容**：
   必須沿用 `EzLearningStore` 的 `U` / `B` / `P`（與 Phase 1 四欄相容）UTF-8 TSV 格式，讓使用者從 Linux / macOS 複製 `ez75-learning.tsv` 到 Windows `%LOCALAPPDATA%\Ez75\ez75-learning.tsv` 可無痛沿用。
6. **單元測試保留 `/UNDEBUG`（`/D` 不關閉 `assert`）**：
   [CMakeLists.txt](CMakeLists.txt) 預設為 `Release` 建置，測試目標必須保留 `/UNDEBUG`（MSVC）與 `-UNDEBUG`（GCC/Clang），避免 `assert()` 被編譯器消除。
7. **名稱與語言規範**：
   輸入法對外顯示名稱固定為 **「輕鬆輸入法2027」**（英文 `Ez75 2027`）；與使用者溝通及技術文件建議使用**繁體中文（zh-TW）**。

---

## 4. 建議第一步（Milestone M0）

**切勿一上來就寫 TSF COM 介面**——COM 跨行程除錯成本極高。請先在純 C++17 層完成以下三塊並通過 CTest：

1. **`.ezdict` 二進位編譯器與唯讀 `EzDictionary` 查詢類別**：
   - 依 [docs/DICTIONARY_SPEC.md](docs/DICTIONARY_SPEC.md) 將 `ez75-main.txt.gz`、`ez75-zhuyin.txt.gz` 編譯為支援 `MapViewOfFile` 的 `.ezdict`。
   - 提供 `matchExact()`、`reverseLookup()`、`isInputCode()` 與執行期 `insertAutoPhrase()` 疊加層。
2. **無框架依賴的 `EzCoreEngine` 狀態機**（位於 `core/`）：
   - 將 `ez75-fcitx5` 的 `EzState` + `EzEngine` 業務邏輯抽離為不依賴 Win32 / TSF 的純 C++17 類別（僅透過 `EzKeyEvent` 輸入與 `EzUiState` / `EzAction` 輸出）。
   - 完整實作 [docs/FUNCTIONAL_SPEC.md](docs/FUNCTIONAL_SPEC.md) 中的 4 種狀態、10 項設定、翻頁導航、頂字上屏、動態以詞定字與字根提示。
3. **擴充無頭測試（Headless State Machine Tests）**：
   - 用模擬按鍵序列測試所有狀態轉移、詞音反查、臨時英文、自動學新詞與排序，確認全部通過後再進入 M1（Windows TSF COM 殼層）。
