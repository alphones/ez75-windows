# 功能規格書 — 輕鬆輸入法2027（對齊 `ez75-fcitx5`）

本文件完整定義 **輕鬆輸入法2027** 的所有輸入行為、狀態機轉移、查詢排序演算法、設定項目與資料格式，作為 Windows TSF 版本 100% 行為對齊的驗收依據（基準：`alphones/ez75-fcitx5` `f05113a`）。

---

## 1. 輸入法識別資訊

| 屬性 | 規格值 |
| :--- | :--- |
| 繁體中文顯示名稱 | `輕鬆輸入法2027` |
| 英文識別名稱 | `Ez75 2027` |
| 語言代碼（LCID） | `0x0404`（zh-TW，繁體中文 — 台灣） |
| 工具列／語言列短標籤 | `輕` |
| 內部設定／資料目錄名稱 | `Ez75`（Windows 建議路徑 `%LOCALAPPDATA%\Ez75\`） |

---

## 2. 按鍵定義與正規化（KeyCode & Normalization）

### 2.1 合法字根字元集（共 66 字元）

```text
KeyCode=!$&'()*+,-./0123456789:;<=>?@[\]^_`abcdefghijklmnopqrstuvwxyz{}~
MaxLength=6
```

- **明確排除的字元**（不可當作一般字根輸入）：
  - 大寫英文字母 `A`–`Z`（保留給「臨時英文混打模式」）
  - `%`、`"`（視特定版本詞庫）以及 `|`（依 `build_dict.py`：保留 `%`、`"`、`|`、`A–Z` 不納入編譯後的 `KeyCode` 表，實作上應以**實際編譯進主字典的 `KeyCode` 表**為 `isInputCode(chr)` 判斷依據）。
  - 注意：`"` 與 `%` 在部分字根表中有符號定義，但編譯後的 `ez75-main.txt.gz` 標頭 `KeyCode` 以實際寫入標頭的 66 字元為準，建議直接讀取 `.ezdict` 標頭中的 `KeyCode` 位元遮罩或集合。

### 2.2 撇號正規化（Apostrophe Normalization）

部分鍵盤配置（如美式國際鍵盤、原住民族語鍵盤）輸入的撇號並非 ASCII `'`（`U+0027`）。進入按鍵處理前，必須先行正規化：

- `U+02BC`（MODIFIER LETTER APOSTROPHE）→ `U+0027` (`'`)
- `U+2019`（RIGHT SINGLE QUOTATION MARK）→ `U+0027` (`'`)
- `U+2018`（LEFT SINGLE QUOTATION MARK）→ `U+0027` (`'`)

### 2.3 修飾鍵過濾規則

1. 按鍵放開事件（KeyUp）與純修飾鍵本身（Shift / Ctrl / Alt / Win）不觸發字根輸入。
2. **`SHOWING` 模式下的 `Alt + 數字鍵`**：
   - 當按下 `Alt`（且未按 `Ctrl`）搭配主鍵盤 `1`–`9`、`0` 或數字鍵盤 `Numpad 1`–`9`、`0` 時，直接選取當前頁對應第 0–9 號候選字並攔截該按鍵。
3. **其他快捷鍵放行**：
   - 若按鍵帶有 `Ctrl`、`Alt`、`Win`（Super）修飾鍵，一律**不攔截**（放行給應用程式處理快捷鍵，如 `Ctrl+C`、`Ctrl+V`、`Alt+Tab`）。

---

## 3. 四態輸入狀態機（Input State Machine）

狀態列舉：`IDLE`（待機）、`CODING`（組字中）、`SHOWING`（候選視窗開啟）、`ENGLISH`（臨時英文混打）。

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> ENGLISH: "TempEnglishMode=true 且輸入 A-Z"
    IDLE --> CODING: "合法字根 KeyCode"

    ENGLISH --> IDLE: "Enter / Space / Esc / BackSpace 清空 / 其他未處理鍵"

    CODING --> SHOWING: "Space 且查有候選字"
    CODING --> IDLE: "Esc / Enter(送出原始碼) / BackSpace 清空"

    SHOWING --> IDLE: "數字鍵選字 / Enter / Esc / 滑鼠點選"
    SHOWING --> CODING: "BackSpace / 續打字根(先上屏再啟新碼)"
```

### 3.1 `IDLE`（待機狀態）
- **收到 `A`–`Z`（且 `TempEnglishMode == true`）**：
  - 清除目前上下文（`lastCommittedWord_`、`recentChars_`）。
  - `code_ = ch`（單一大寫字母），轉入 `ENGLISH` 狀態。
  - 更新 Preedit（顯示英文緩衝字串）與底部提示 `"英文模式（Enter/Space 送出，Esc 取消）"`。
- **收到合法 `KeyCode` 字元**：
  - 清除無符合提示，附加字元至 `code_`，轉入 `CODING` 狀態，更新 Preedit。
- **收到其他未處理且非修飾鍵的按鍵**（如直接按空白鍵、標點、Enter 等）：
  - **必須清除上下文記憶**（`clearContext()`），確保不相干文字不會錯誤連成 Bigram 或自動學新詞；按鍵放行給應用程式。

### 3.2 `ENGLISH`（臨時英文混打模式）
- **Preedit 顯示**：直接顯示 `code_` 原文（如 `GitHub`），游標位於尾端。
- **底部提示（AuxDown）**：`"英文模式（Enter/Space 送出，Esc 取消）"`。
- **按鍵行為**：
  - `Esc`：清空緩衝並重置回 `IDLE`（不送出文字，攔截）。
  - `BackSpace`：刪除 `code_` 最後 1 個字元；若清空則回到 `IDLE`（攔截）。
  - `Enter` / `Numpad Enter`：上屏 `code_` 原文，重置回 `IDLE`（攔截）。
  - `Space`：上屏 `code_ + " "`（含尾隨空白），重置回 `IDLE`（攔截）。
  - ASCII 可印字元 `0x21`–`0x7E`（`!` 到 `~`）：附加至 `code_`，更新 Preedit（攔截）。
  - **其他未處理按鍵**：先上屏 `code_` 原文並重置回 `IDLE`，**但不攔截該按鍵**（放行給系統或應用程式處理，例如方向鍵或 Enter 以外的控制鍵）。

### 3.3 `CODING`（字根組字狀態）
- **Preedit 顯示**：
  - 若 `code_.size() > 1 && code_[0] == '\\'`：呼叫 `ez75::codeToZhuyin(code_)`，顯示大千式注音（例如 `詞音：ㄉㄧㄢˋ`）。
  - 否則：呼叫 `ez75::codeToRadicals(code_)`，顯示輕鬆字根漢字／符號（例如 `6'` → `雨Ｌ`）。
  - 若 `LivePreview == true`：每次字根變動即時執行候選查詢並顯示候選清單（無結果時清空候選清單，不強制跳出無符合提示）。
- **按鍵行為**：
  - 合法 `KeyCode` 字元：附加至 `code_`，更新 Preedit（攔截）。
  - `Space`：執行候選字查詢：
    - 若查有候選字 → 進入 `SHOWING` 狀態，顯示候選窗（若啟用字根提示則同步更新 AuxDown）。
    - 若無候選字且 `ShowNoMatchHint == true` → 維持 `CODING`，於候選窗提示列顯示 `"無符合字詞"`（於下次按合法字根、BackSpace 或 Esc 時清除）。
  - `BackSpace`：刪除 `code_` 最後一個 UTF-8 字元；若刪除後為空則回到 `IDLE`（若 `LivePreview` 開啟亦關閉候選窗）。
  - `Esc`：清空組字與上下文並重置回 `IDLE`。
  - `Enter` / `Numpad Enter`：直接將原始 ASCII `code_` 字串上屏，並重置回 `IDLE`。

### 3.4 `SHOWING`（候選視窗顯示狀態）
- **數字鍵選字**：
  - 主鍵盤 `1`–`9`、`0`（對應 0–9 索引）或 `Numpad 1`–`9`、`0`，在無修飾鍵且索引 `< 當前候選數`（或當前頁內標籤）時選取候選並上屏（攔截）。
  - `Alt + 1..9/0` 同理選取候選。
  - **注意**：在「輕鬆輸入法」中，數字鍵本身也是字根（如 `1=│`、`6=雨`）。只有在 `SHOWING` 狀態且該數字在有效選字範圍內才當作選字鍵；否則視為續打字根。
- **續打字根（頂字上屏）**：
  - 若輸入非選字用的合法 `KeyCode` 字元：
    - 當 `CommitOnNextCode == true`：先將**目前高亮候選字**上屏（觸發學詞與上下文記錄），再以新按下的字根開啟下一筆 `CODING`。
    - 當 `CommitOnNextCode == false`：將原始 `code_` 上屏並重置，再以新字根開啟 `CODING`。
- **游標移動與翻頁**：
  - `Right` / `Down` / `Tab`：移至下一個候選字（跨頁需自動翻頁），並更新底部字根提示。
  - `Left` / `Up` / `Shift+Tab`：移至上一個候選字，並更新底部字根提示。
  - `PageDown` / `Space`：翻至下一頁；若已在最後一頁，**循環回到第 1 頁**（並更新字根提示）。
  - `PageUp`：翻至上一頁；若已在第 1 頁，**循環跳至最後一頁**（並更新字根提示）。
- **確認／退回／取消**：
  - `Enter` / `Numpad Enter`：選取目前高亮（cursorIndex）的候選字上屏。
  - `BackSpace`：退回 `CODING` 狀態；若 `LivePreview == false` 則關閉候選窗，保留原本 `code_` 繼續編輯。
  - `Esc`：清空組字與上下文並重置回 `IDLE`。
- **滑鼠點擊候選項目**：必須呼叫與鍵盤選字完全相同的 `onCandidateCommitted(code, word)` 流程（同步觸發學詞、Bigram 與自動學新詞）。

---

## 4. 候選字查詢與排序管線（Lookup & Ranking）

### 4.1 三階段查詢流程

輸入編碼 `code_` 後，依序執行：

1. **主字典精確查詢（Exact Match）**：
   - 自編譯主字典（`ez75-main`）與執行期自動學新詞（`Auto` 詞條）找出所有編碼完全等於 `code_` 的候選，保留原始 `dictIndex` 與優先旗標（`0=User`, `1=Auto`, `2=Main`）。
2. **單字注音反查疊加（`\` 開頭詞音模式）**：
   - 若 `code_.size() > 1 && code_[0] == '\\'`，延遲載入 `ez75-zhuyin` 字典並以相同 `code_` 精確查詢，將結果接續附加於主字典結果之後（`dictIndex` 加上 `baseOffset` 保持相對順序）。
3. **動態以詞定字 Fallback**：
   - 若前兩步結果為空（`matches.empty()`），呼叫 `ez75::phraseSlicePrefixes(code_, pos1Based)`（適用於長度 ≥ 4 且尾碼為 `1`–`9` 的編碼，包含 `prefix` 及若有重複 `` ` `` / `\` 的第二前綴）。
   - 以這些 `prefix` 查詢主字典，過濾字數 ≥ 2 的詞組，取出第 `pos1Based - 1` 個 UTF-8 字元作為單字候選。

### 4.2 去重與五層排序（`EzLearningStore::sortCandidates`）

已實作於 [core/ezlearning.cpp](../core/ezlearning.cpp)，Windows 端直接呼叫即可：

1. **候選去重**：依 `word` 去重（保留較高優先旗標與較小 `dictIndex`）。
2. **當 `LearningMode == Off`**：依 `(flagPriority ASC, dictIndex ASC)` 排序，完全維持原裝字頻順序。
3. **當 `LearningMode == MRU` 或 `Frequency`**：分 5 層（Tier 0–4）穩定排序：
   - **Tier 0**：`flagPriority == 0`（使用者自訂詞）
   - **Tier 1**：Bigram 命中（`ContextRanking == true` 且 `prevWord` 存在於 `bigrams_`）
   - **Tier 2**：Unigram 命中（曾被選取過的 `(code, word)`）
   - **Tier 3**：`flagPriority == 1`（尚未有本次統計的 `Auto` 詞）
   - **Tier 4**：一般主字典詞條
   - **同層（Tier 1 / Tier 2）內部排序**：
     - `MRU`：`lastUsedSeq DESC` → `count DESC` → `dictIndex ASC`
     - `Frequency`：`count DESC` → `lastUsedSeq DESC` → `dictIndex ASC`
   - **其餘同層**：`dictIndex ASC`。

---

## 5. 上下文連續性、自動學新詞與字根提示

### 5.1 上屏回呼（`onCandidateCommitted(code, word)`）

1. 若 `isPureCJK(word)`（全部字元皆落在 `U+4E00..U+9FFF` 或 `U+3400..U+4DBF`）：
   - 若為單一漢字（`utf8CharCount(word) == 1`）且 `!code.empty() && code.size() <= 2 && code[0] != '\\' && code[0] != '/'`：將 `{code, word}` 推入 `recentChars_` 滑動視窗（最多保留最近 4 字）。
   - 否則清空 `recentChars_`（已選多字詞組、注音反查或筆劃碼不參與組詞視窗）。
   - 呼叫 `recordCommittedWord(code, word, lastCommittedWord_, recentChars_)`：
     - 記錄 Unigram（若 `LearningMode != Off`）。
     - 記錄 Bigram（若 `ContextRanking == true` 且 `prevWord` 與 `word` 皆為純 CJK）。
     - 若 `AutoPhrase == true` 且 `recentChars_.size() >= 2`：檢查視窗尾端 2、3、4 字組合，透過 `buildEzPhraseCode()` 產碼：
       - **2 字詞**：`code0 + code1`（總長 ≤ 6）。
       - **3–4 字詞**：各字取第 1 碼串接（長度 3 或 4）。
       - 若詞條尚未存在於字典且未學過，累計觀察次數（觀察表超過 2000 筆時清理 `count <= 1` 項目）；達 `AutoPhraseThreshold`（預設 2）即寫入 `autoPhrases_`（TSV `P` 紀錄）並即時插入執行期字典。
   - 更新 `lastCommittedWord_ = word`。
2. 若非純 CJK（如標點、英文、符號）：
   - 僅記錄 Unigram（若適用），並呼叫 `clearContext()` 清空 `lastCommittedWord_` 與 `recentChars_`。
3. 達到批次寫入門檻（每 20 次選字／記錄）或引擎銷毀／失去焦點存檔時，原子寫入 `ez75-learning.tsv`。

### 5.2 字根反查提示（`formatRadicalHint`）

- 依 `RadicalHintMode` 決定是否於候選窗底部顯示提示：
  - `Off`（預設）：不顯示。
  - `ReverseLookup`：僅在 `code_.size() > 1 && code_[0] == '\\'`（注音反查）時顯示。
  - `Always`：所有候選狀態皆顯示目前高亮候選字的拆碼。
- **顯示格式**（由 [core/ezradical.cpp](../core/ezradical.cpp) 的 `formatRadicalHint` 產生）：
  - **單字**：`<字根中文> <編碼>`（例如 `雨Ｌ 6'`）。
  - **多字詞**（最多取前 4 個 CJK 字元）：`<字1><碼1> <字2><碼2> ...`（例如 `電6' 腦bw`）。
- 反向查碼規則（`lookupCharCode(singleChar)`）：僅採非 `\` 開頭且長度 ≤ 4 的主字典編碼，並進行快取。

---

## 6. 全 10 項設定項目規格

Windows 設定介面與設定檔（JSON / INI / Registry）必須完整支援下列 10 項（Key 名稱與預設值完全一致）：

| Key | 繁體中文標籤 | 型別／範圍 | 預設值 |
| :--- | :--- | :--- | :--- |
| `PageSize` | 每頁候選字數 | `int` (`3`–`10`) | `10` |
| `CommitOnNextCode` | 選字時續打字根自動頂字上屏 | `bool` | `true` |
| `LearningMode` | 動態學詞排序模式 | `Off` / `MRU` / `Frequency` | `MRU` |
| `LivePreview` | 輸入字根時即時顯示候選預覽 | `bool` | `false` |
| `ShowNoMatchHint` | 無符合字詞時顯示提示 | `bool` | `true` |
| `ContextRanking` | 啟用上下文關聯排序（Bigram） | `bool` | `true` |
| `AutoPhrase` | 自動學習連續輸入的新詞（2–4字） | `bool` | `true` |
| `AutoPhraseThreshold` | 自動學新詞觸發次數門檻 | `int` (`2`–`5`) | `2` |
| `TempEnglishMode` | 大寫字母啟動臨時英文混打模式 | `bool` | `true` |
| `RadicalHintMode` | 字根反查提示模式 | `Off` / `ReverseLookup` / `Always` | `Off` |

> **Windows 專屬擴充選項（建議新增於設定頁，不影響核心）**：
> - `ToggleKey`：中／英切換快捷鍵（如 `Shift` 單擊 / `Ctrl+Space` / `None`），滿足 Windows 使用者習慣，同時與 `TempEnglishMode`（大寫字母臨時混打）互補不衝突。

---

## 7. 跨平台學詞檔規格（`ez75-learning.tsv`）

- **Windows 儲存路徑**：`%LOCALAPPDATA%\Ez75\ez75-learning.tsv`
- **編碼與換行**：UTF-8（無 BOM），`\n` 分隔；讀取時容許 `\r\n`。
- **紀錄類型（Tab 分隔）**：
  - `U\t<code>\t<word>\t<count>\t<lastUsedSeq>` — Unigram 選字統計（上限 `10,000` 筆，超限修剪至 80%）。
  - `B\t<prevWord>\t<curWord>\t<count>\t<lastUsedSeq>` — Bigram 上下文統計（上限 `20,000` 筆，超限修剪至 80%）。
  - `P\t<code>\t<phrase>` — 自動學到的 2–4 字新詞。
  - 相容舊版 4 欄：`<code>\t<word>\t<count>\t<lastUsedSeq>`（等同 `U` 紀錄）。
- **原子寫入**：先寫入 `.tmp` 檔，確認 flush 成功後再替換目標檔案（Windows 端細節見 [ARCHITECTURE_WINDOWS.md](ARCHITECTURE_WINDOWS.md)）。
