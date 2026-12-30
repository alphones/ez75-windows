# 跨平台移植 Handoff：`ez75-windows`（`main` / `v1.1.1`）→ `ez75-fcitx5`

本文件提供 Linux 端（或跨主機 Agent）將 **`ez75-windows` `main` 分支（`v1.1.1`）** 已完成的「**雙模式（經典逐字詞 ＋ 無空白連續流）＋ 單一統一合成詞庫（`ez75-main.ezdict`）＋ 離線台灣繁中 Viterbi 整句猜字引擎（`ez75-lm.ezlm`）**」完整移植至 [`alphones/ez75-fcitx5`](https://github.com/alphones/ez75-fcitx5) 的權威交接指引。

> **已取代舊版同步文件**：本文件涵蓋 `v1.0.1` 的 [SYNC_TO_FCITX5.md](SYNC_TO_FCITX5.md) 所有變更（授權檔 `ezphrase.txt`、`NOTICE.md` 與 75 個 Big5 缺字如「喆」），Linux 端可直接以本文件為單一準據建置新版。
>
> **跨平台優勢**：`core/ezdict.{h,cpp}`、`core/ezlm.{h,cpp}`、`core/ezdecoder.{h,cpp}`、`core/ezengine_core.{h,cpp}`、`core/ezlearning.{h,cpp}`、`core/ezradical.{h,cpp}` 皆為純標準 C++17 實作，並內建 **POSIX `mmap`**，完全不含 Win32 API。

---

## 1. 來源基準與分支策略

- **來源倉庫**：`https://github.com/alphones/ez75-windows`（**`main` 分支 / `v1.1.1`**）
  - `raw.githubusercontent.com/.../main/...` 連結已上線，可直接存取；若跨目錄本機作業，亦可直接自 `ez75-windows/` 複製。
- **目標倉庫**：`https://github.com/alphones/ez75-fcitx5`
  - 建議於 `ez75-fcitx5` 先保留目前經典版作為 Git tag（例如 `v1.0.x-classic`）或分支，再於 `main` 或新分支整合本版。

---

## 2. 需自 `ez75-windows`（`main`）引用的完整檔案清單

| 來源（`ez75-windows` `main`） | Raw URL（push `main` 後可用） | 目標（`ez75-fcitx5`） | 說明 |
| :--- | :--- | :--- | :--- |
| `core/ezdict.h`, `core/ezdict.cpp` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/core/ezdict.h` | `src/ezdict.h`, `src/ezdict.cpp` | 記憶體映射字典 v1/v2（POSIX `mmap`、`matchExactFullCode`） |
| `core/ezlm.h`, `core/ezlm.cpp` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/core/ezlm.h` | `src/ezlm.h`, `src/ezlm.cpp` | 記憶體映射離線語言模型（量化 `int16`、`wordId` / `bigramLogProbByIds`） |
| `core/ezdecoder.h`, `core/ezdecoder.cpp` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/core/ezdecoder.h` | `src/ezdecoder.h`, `src/ezdecoder.cpp` | `K=8` Beam Viterbi 連續流解碼器（`FULL_CODE_BIT` 隔離、`LockedSpan`、`includeAltLengths` 效能最佳化） |
| `core/ezengine_core.h`, `core/ezengine_core.cpp` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/core/ezengine_core.h` | 參考實作或直接共用 | 無平台依賴雙模式狀態機（`Off` / `ContinuousStream`、#1/#2 UX、24 字防溢出） |
| `core/ezlearning.h`, `core/ezlearning.cpp` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/core/ezlearning.h` | 比對補齊 `src/ezlearning.{h,cpp}` | `CandidateRankItem`、TSV `U`/`B`/`P`、上下文 Bigram、自動學新詞 |
| `core/ezradical.h`, `core/ezradical.cpp` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/core/ezradical.h` | 比對補齊 `src/ezradical.{h,cpp}` | 字根表、注音反查 preedit、臨時英文、以詞定字 `phraseSlicePrefixes` |
| `tools/build_ezsynth.py` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/tools/build_ezsynth.py` | `scripts/build_ezsynth.py` | 統一合成 `ez75-main.ezdict` v2（全碼 + 經典 3/4 碼縮寫 + `\` 防護） |
| `tools/build_ezlm.py` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/tools/build_ezlm.py` | `scripts/build_ezlm.py` | 編譯 `ez75-lm.ezlm` |
| `tools/build_ezdict.py` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/tools/build_ezdict.py` | `scripts/build_ezdict.py` | 編譯 `ez75-zhuyin.ezdict`（v2） |
| `data/ez75-chars.txt.gz` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/data/ez75-chars.txt.gz` | `data/ez75-chars.txt.gz` | `40.8 KiB`、`14,393` 筆配對、`13,007` 漢字（含 75 個 Big5 缺字如「喆」、單鍵 `\`→「的」、`\\`→「＼」、恢復現代標點） |
| `data/ez75-lm.txt.gz` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/data/ez75-lm.txt.gz` | `data/ez75-lm.txt.gz` | `1.34 MiB`（`152,168` Unigram + `80,000` capped Bigram） |
| `data/ez75-zhuyin.txt.gz` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/data/ez75-zhuyin.txt.gz` | `data/ez75-zhuyin.txt.gz` | `37,565` 筆（含 75 個增補 Big5 缺字如 `\5k6`→「喆」） |
| `ezphrase.txt` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/ezphrase.txt` | `ezphrase.txt` | **原封不動隨附（嚴禁修改任何字元）** |
| `NOTICE.md` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/NOTICE.md` | `NOTICE.md` | 授權聲明、詞庫修改紀錄、第三方來源與非官方聲明（調整為 Linux 檔名／路徑即可） |
| `tests/test_dict.cpp`, `tests/test_lm.cpp`, `tests/test_sentence.cpp` | `https://raw.githubusercontent.com/alphones/ez75-windows/main/tests/test_sentence.cpp` | `tests/` | 雙模式隔離、30 句基準測試、鎖字學習與 `\`→「的」迴歸測試 |

> **不需要再複製舊版 `data/ez75-main.txt.gz`（265,906 筆靜態大詞庫）或獨立 `ez75-synth.ezdict`**。`v1.1` 已統一收斂為單一合成詞庫 `ez75-main.ezdict` v2。

### `ez75::` 核心介面相容確認
若 `ez75-fcitx5` 沿用既有 `src/ezlearning.{h,cpp}` / `src/ezradical.{h,cpp}`，請確認包含下列符號（缺漏時直接同步 Windows `core/` 版本）：
- `ez75::CandidateRankItem`（含 `code`, `word`, `dictIndex`, `flagPriority`）
- `ez75::utf8CharCount(std::string_view)`、`ez75::utf8CharAt(std::string_view, size_t)`、`ez75::isPureCJK(std::string_view)`
- `ez75::EzLearningStore::lookup()`、`lookupContext()`、`size()`、`bigramSize()`
- `ez75::codeToRadicals()`、`ez75::codeToZhuyin()`、`ez75::phraseSlicePrefixes()`

---

## 3. 核心架構與關鍵防護（必讀）

### A. 單一統一合成詞庫 `ez75-main.ezdict` v2
由 `build_ezsynth.py ez75-chars.txt.gz ez75-lm.txt.gz ez75-main.ezdict` 產生：
- 規格：**`209,770` 組編碼、`281,311` 筆條目**（`full=215,941`, `abbrev=65,370`）、反查 `13,007` 字、檔案約 **`7.37 MB`（`7.0 MiB`）**。
- **`FULL_CODE_BIT = 0x80000000` 隔離機制**：
  - **`FULL_CODE_BIT = 1`**：1–2 碼單字、單鍵 `\`→「的」、`\\`→「＼」、標點（1–4 碼）及 2–5 字全碼詞（上限 10 碼）。**`ContinuousStream` 僅透過 `matchExactFullCode()` 查詢**，完全不會被 3/4 碼縮寫詞干擾切詞。
  - **`FULL_CODE_BIT = 0`**：由 LM Unigram 自動合成的 3/4 碼首碼縮寫詞（如 `,bj`→「小朋友」／「牛肉麵」、`om,j`→「人工智慧」、`y1y`→「新北市」）。**僅供經典模式（`Off`）透過 `matchExact()` 查詢**，並於經典模式將精確查詢上限鎖在 **4 碼**（`lookupCodeWithFallbacks(code, dctx, out, 4)`），避免誤觸 5–10 碼連續流長詞。

### B. 反斜線 `\` 雙重用途防護（已內建於 `build_ezsynth.py`）
- **保留** 1 碼 `\ 的`、2 碼 `\\ ＼`，以及非開頭的 `\` 合成詞（例如 `,i\6'bw` →「我的電腦」）。
- **排除** `\` 進入 `reverse_best`（`lookupCharCode("的")` 維持 `,n`，不會變成 `\`）。
- **排除** `\` 進入 `char_first_keys`（任何經典 3/4 碼縮寫詞皆不以 `\` 開頭）。
- **跳過** `len(code) >= 2 and code.startswith("\\")` 的合成詞，確保 `\5k6`（喆）、`\-3`（爾／耳）等 `\` 注音反查完全不受污染。

### C. 高速尾詞糾錯（#1）與自動整句標點（#2）
- **常駐精簡橫排候選條**：`ContinuousStream` 組字中維持 `compactHorizontalStrip = true`（最多 5 項，不搶佔 `0–9` 數字字根鍵）。查詢時傳入 `includeAltLengths = false` 並預先快取 `prevState.lmWordId`（`avgLatency ≈ 3.2 ms/sentence`）。
- **`Space`**：一鍵輪換目前段落候選並鎖定（重複按 `Space` 可依序循環，改完直接續打）。
- **`Down`**：展開完整直排多頁候選窗（含替代切詞長度與 >5 筆候選）。
- **`Tab` / `Shift+Tab`**：免離手在段落間向後／向前跳轉。
- **`Alt+1..5` / 滑鼠點擊**：直接鎖定橫排候選條項目。
- **現代標點自動整句上屏**：`Ctrl+,`（`，`）、`Ctrl+.`（`。`）、`Ctrl+;`（`；`）、`Ctrl+'`（`、`）與句尾 `!`（`！`）、`?`（`？`），在 `SENTENCE` 下自動將整句連同全形標點上屏，在 `IDLE` 下直接送出。
- **恢復經典全形標點**：`...`（`…`）、`---`（`—`）、`()`（`（）`）、`[]`（`「」`）、`[[]]`（`『』`）、`<<>>`（`《》`）、`<>`（`〈〉`）。

---

## 4. Fcitx5 端整合步驟

### 步驟 A — `src/ezconfig.h`（精簡為雙模式）
```cpp
FCITX_CONFIG_ENUM(EzSentenceMode, Off, ContinuousStream)
```
在 `FCITX_CONFIGURATION(EzConfig, ...)` 加入：
```cpp
Option<EzSentenceMode> sentenceMode{
    this, "SentenceMode", "輸入模式",
    EzSentenceMode::ContinuousStream};
```
> 若希望 Linux 端預設維持經典即打即出，改設為 `EzSentenceMode::Off`，使用者仍可在 Fcitx5 設定介面切換雙模式。

### 步驟 B — `src/ezengine.h` / `src/ezengine.cpp`
1. 成員變數：`ez75::EzDictionary mainEzDict_;`、`mutable ez75::EzDictionary zhuyinEzDict_;`、`ez75::EzLanguageModel lm_;`。
2. 建構時自 `/usr/share/fcitx5/table/`（`StandardPath` / `FCITX_INSTALL_PKGDATADIR`）載入 `ez75-main.ezdict`、`ez75-lm.ezlm`，並對 `ez75-zhuyin.ezdict` 採用延遲載入。
3. 自動詞同步：`learnWord()` 與載入 `ez75-learning.tsv` 後，同步呼叫 `mainEzDict_.insertAutoPhrase(code, word)`。
4. 經典模式查詢呼叫 `lookupCodeWithFallbacks(code, makeDecoderContext(), out, 4)`。

### 步驟 C — `src/ezstate.h` / `src/ezstate.cpp`
1. 狀態列舉：`enum class EzMode { IDLE, CODING, SHOWING, ENGLISH, SENTENCE };`。
2. 操作行為完整對齊 `core/ezengine_core.cpp`（雙模式切換、`Left`/`Right`/`Tab`/`Shift+Tab`/`Down`/`Space`/`BackSpace`/`Enter`/`Escape`、超過 **24 字**自動將首段上屏防溢出、大寫 `A–Z` 臨時英文）。
3. **Fcitx5 分段 Preedit 渲染**（對應 Windows TSF 三段 Display Attributes）：
   - `Target`：`preedit.append(seg.word, TextFormatFlag::HighLight | TextFormatFlag::Underline);`（記錄 `caretUtf8Offset`）
   - `Converted` / `Locked` / `RawCoding`：`preedit.append(seg.word, TextFormatFlag::Underline);`
   - 呼叫 `preedit.setCursor(caretUtf8Offset)` 後，依 `CapabilityFlag::Preedit` 設至 `setClientPreedit` 或 `setPreedit`。
4. **候選窗渲染**：
   - 當 `compactHorizontalStrip == true` 時，可設 Fcitx5 候選列表 `setLayoutHint(CandidateLayoutHint::Horizontal)` 呈現單排精簡橫條；按下 `Down` 展開完整多頁時切換為 `CandidateLayoutHint::Vertical`。
   - **重要**：未展開直排多頁窗時，**絕不可用無修飾 `0–9` 數字鍵選字**（數字鍵是輕鬆法字根）。
5. **鍵盤事件與修飾鍵攔截防踩坑規範（對應 Windows `v1.1.1` 實測修復）**：
   - **`Alt + 1..5`（橫排條）與 `Alt + 1..9/0`（直排窗）選字**：
     - **不可**直接比對 `event.key().states() == KeyState::Alt`（Linux 上 `NumLock` / `CapsLock` / `Mod2` 位元會導致比對失敗）；務必使用 `states.test(KeyState::Alt) && !states.test(KeyState::Ctrl) && !states.test(KeyState::Super)`（排除 `NumLock`/`CapsLock` 干擾）。
     - 務必檢查 `event.rawKey().sym()`（比對 `FcitxKey_1`..`FcitxKey_9`、`FcitxKey_0` 及 `FcitxKey_KP_1`..`FcitxKey_KP_0`），避免帶 `Alt` 時 `sym()` 被轉譯成無效字元。
     - **僅在 `mode == EzMode::SENTENCE` 或 `EzMode::SHOWING` 且索引位於有效候選範圍內時**處理並呼叫 `event.filterAndAccept()`（攔截送往瀏覽器／終端機／選單列的分頁快捷鍵）；處於待機（`IDLE`）、組碼（`CODING`）、臨時英文（`ENGLISH`）或索引超出候選數量時**不可**呼叫 `filterAndAccept()`，確保應用程式原生 `Alt + 1..9` 快捷鍵完全不受影響。
     - `event.isRelease()` 一律放行，且不可吃掉單獨的 `Alt_L` / `Alt_R` 鍵事件，避免造成桌面或視窗選單列卡鍵。
   - **`Ctrl + ,` / `Ctrl + .` / `Ctrl + ;` / `Ctrl + '` 標點快捷鍵**：
     - 同樣以 `states.test(KeyState::Ctrl) && !states.test(KeyState::Alt) && !states.test(KeyState::Super)` 搭配 `event.rawKey().sym()`（`FcitxKey_comma` / `FcitxKey_period` / `FcitxKey_semicolon` / `FcitxKey_apostrophe`）判斷（X11/Wayland 下帶 `Ctrl` 通常不會產出可列印 UTF-8 字元）。
     - **僅於 `ContinuousStream` 模式下攔截**；經典模式（`Off`）完全放行，避免搶佔編輯器（如 VS Code）的 `Ctrl+.` Quick Fix 等原生快捷鍵。
   - **`\` →「的」與 `\` 注音反查共存**：
     - 確認單鍵 `\` 走 `codeToRadicals("\\")` 而非 `codeToZhuyin`，且 `build_ezsynth.py` 已保留 1 碼 `\ 的`、2 碼 `\\ ＼` 與非開頭 `,i\6'bw`（我的電腦），同時排除長度 ≥ 2 且以 `\` 開頭的合成詞與縮寫。

### 步驟 D — `CMakeLists.txt`
1. 將 `src/ezdict.cpp`、`src/ezlm.cpp`、`src/ezdecoder.cpp` 加入 `ez75table`。
2. `find_package(Python3 REQUIRED COMPONENTS Interpreter)`，並新增 3 個 `add_custom_command`：
   - `ez75-main.ezdict` ← `scripts/build_ezsynth.py data/ez75-chars.txt.gz data/ez75-lm.txt.gz`
   - `ez75-zhuyin.ezdict` ← `scripts/build_ezdict.py data/ez75-zhuyin.txt.gz`
   - `ez75-lm.ezlm` ← `scripts/build_ezlm.py data/ez75-lm.txt.gz`
3. 註冊 CTest（均加 `-UNDEBUG`）：`test_dict`、`test_lm`、`test_sentence`（參數：`ez75-main.ezdict` `ez75-zhuyin.ezdict` `ez75-lm.ezlm`）。

### 步驟 E — `deploy.sh`、`scripts/package_release.sh` 與授權檔
1. **`deploy.sh`**：在備份與複製至 `$TABLEDIR`（`/usr/share/fcitx5/table/`）處加入 `ez75-main.ezdict`、`ez75-zhuyin.ezdict`、`ez75-lm.ezlm`（移除或備份任何舊版 `ez75-synth.ezdict`）。
2. **`scripts/package_release.sh`**：必備檔案納入 `ez75-main.ezdict`、`ez75-zhuyin.ezdict`、`ez75-lm.ezlm`、`ezphrase.txt`、`NOTICE.md`、`LICENSE`。
3. **授權合規**：嚴禁修改 `ezphrase.txt` 任何字元；`NOTICE.md` 註明 `ez75-chars.txt.gz`、`ez75-lm.txt.gz`（McBopomofo MIT + rime-essay LGPL-3.0）與 `ez75-zhuyin.txt.gz`（libchewing LGPL-2.1+）來源與非官方聲明。

---

## 5. 不可破壞的不變量

- 嚴禁修改 `ezphrase.txt` 任何字元。
- 保留 `ez75-learning.tsv` 跨平台相容格式（`U`/`B`/`P` 紀錄）。
- 經典模式（`Off`）精確查詢碼長上限 **4 碼**；保留 `\`+`Space` →「的」、`gr` / `\5k6` →「喆」、`,bj` / `om,j` 縮寫與 `om,j2` 動態以詞定字。
- 連續流模式（`ContinuousStream`）僅查詢 `FULL_CODE_BIT=1` 條目；未展開直排多頁窗時，`0–9` 數字鍵必須保持為合法字根。
- **組字期間 `Alt + 1..5`（橫排條）／`Alt + 1..9/0`（直排窗）必須能直接選字且不被瀏覽器／選單列搶走**；非組字期間或超出候選數時必須放行交還應用程式。
- 保留內部 ID `ez75` / `ez75table` 與對外顯示名稱「輕鬆輸入法2027」。

---

## 6. Linux 端驗證檢查清單

- [ ] `cmake -B build && cmake --build build` 零警告編譯通過。
- [ ] `ctest --test-dir build --output-on-failure` 全數通過：
  - `test_dict`：`maxCodeLen == 10`、`FULL_CODE_BIT` 隔離通過、`\`→「的」與 `\\`→「＼」存在、`gr` 與 `\5k6` 含「喆」。
  - `test_sentence`：30 句連續流基準測試預期達 **`25/30`（`83.33%`）整句命中、`185/192`（`96.35%`）字元正確率、平均 `< 5.0 ms/sentence`**。
- [ ] `nm -D build/ez75table.so | grep fcitx_addon_factory_instance` 確認匯出符號存在。
- [ ] `./scripts/package_release.sh` 產出的 `.tar.gz` 內含 `ez75-main.ezdict`、`ez75-zhuyin.ezdict`、`ez75-lm.ezlm`、`ezphrase.txt`、`NOTICE.md`、`LICENSE`。
- [ ] **提示使用者手動執行 `sudo ./deploy.sh`**（Agent 不可執行互動式 `sudo`），並於 Fcitx5 實機測試：
  - 經典模式（`Off`）：`\` + `Space` →「的」（續打自動上屏）、`,bj` →「小朋友」／「牛肉麵」、`om,j` →「人工智慧」、`om,j2` → 含「工」、`gr` / `\5k6` → 含「喆」。
  - 連續流（`ContinuousStream`）：`\` →「的」、`,i\6'bw` →「我的電腦」、`myvbypwp4barmmy` →「不好意思請問一下」、`z4/r6'bw,,,,ci` →「這台電腦多少錢」、`k7.mg'g//r1'` →「大家一起去台北」、`Ctrl+,` / `!` / `?` 自動整句上屏、`...` / `---` / `()` / `[]`。
  - **跨視窗類型修飾鍵實測**（於原生 **GTK/Qt 程式** 與 **Chromium/Electron** 如 Chrome、VS Code 各測一次）：
    - 連續流組字中按 `Alt + 1..5` 能立即鎖定對應橫排候選，**不觸發分頁切換或視窗選單列**；按 `Enter` 上屏回到 `IDLE` 後，`Alt + 1..5` 恢復為應用程式原本快捷鍵。
    - 連續流組字中按 `↓` 展開直排窗後，`1..9/0` 與 `Alt + 1..9/0` 皆可選字；未開直排窗時直接按 `0–9` 仍作為輕鬆字根輸入。
    - 連續流中 `Ctrl+,` / `Ctrl+.` / `Ctrl+;` / `Ctrl+'` 正常整句上屏並附全形標點；切換至經典模式（`Off`）後 `Ctrl+.` 等快捷鍵交還應用程式。
