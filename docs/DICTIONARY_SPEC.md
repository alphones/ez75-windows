# 詞庫與 `.ezdict` 二進位格式規格（`DICTIONARY_SPEC.md`）

本文件說明 `data/` 內純文字詞庫來源的格式與不可破壞規則，並定義 Windows 端取代 `libime::TableBasedDictionary` 所需的唯讀記憶體映射二進位格式（`.ezdict`）。

---

## 1. 詞庫來源檔案（`data/`）

本專案已自 `ez75-fcitx5` 最新編譯字典完整匯出以下三個檔案：

| 檔案 | 條目數 | 內容與用途 |
| :--- | :--- | :--- |
| [data/ez75-main.txt.gz](../data/ez75-main.txt.gz) | **265,906 筆**（檔頭含授權與修改聲明） | 主字典（單字、詞組、符號、`\` 詞音詞組、`/` 筆劃碼），**已還原原裝輕鬆字頻順序**，尾端增補 75 個 Big5 缺字 |
| [data/ez75-zhuyin.txt.gz](../data/ez75-zhuyin.txt.gz) | **37,565 筆**（含標頭 37,568 行） | 單字大千式注音反查字典（全為 `\` 開頭編碼，如 `\,4 誒`、`\-3 爾`），尾端增補 75 個 Big5 缺字 |
| [data/ez75-modern-extra.txt](../data/ez75-modern-extra.txt) | **155 詞 / 193 筆** | 台灣現代詞彙、現行行政區與標點補充清單 |
| [data/ez75-big5-extra.txt](../data/ez75-big5-extra.txt) | **75 字**（95 主碼／188 注音碼） | 台灣常見 Big5 缺字精選增補表（含「喆」等人名、地名、招牌與異體字） |

### 純文字格式

```text
KeyCode=!$&'()*+,-./0123456789:;<=>?@[\]^_`abcdefghijklmnopqrstuvwxyz{}~
Length=6
[Data]
! ！
!! !
!) ！）
...
```

- 編碼與詞條以單一空白（`0x20`）分隔：`<code> <word>`，UTF-8 編碼。
- `[Data]` 之前允許以 `#` 開頭的註解聲明行（編譯器 [tools/build_ezdict.py](../tools/build_ezdict.py) 會自動略過），並包含兩行 metadata（`KeyCode=...` 與 `Length=6`）及 `[Data]` 標記。

---

## 2. 編譯時必須遵守的保護規則

1. **嚴格保留同碼內的條目順序**：
   `libime_tabledict` 與本來源檔中，同一編碼（例如 `a` 或 `bw`）的多個候選字是依**原裝輕鬆詞頻順序**排列的。編譯 `.ezdict` 時，只可對「編碼索引表（Code Index）」排序以支援二分搜尋，**同一編碼下的詞條陣列必須保持輸入檔案中的原始相對順序**（其索引即為 `CandidateRankItem::dictIndex`）。
2. **保留 `KeyCode` 合法字元集合**：
   以檔案標頭 `KeyCode=` 為準（共 66 字元），供執行期 `isInputCode(uint32_t cp)` 查詢使用（O(1) bitset / 128-byte bool 查表）。
3. **保留所有特殊合法條目**：
   - `/` 開頭之 4–6 碼筆劃字（2,338 筆）
   - 3 碼符號碼（27 筆，如 `->1`~`->9`、`m>1`~`m>9`、`/m2`）
   - 不可再套用舊式靜態切字展開；以詞定字一律於執行期由 `ez75::phraseSlicePrefixes()` 動態處理。

---

## 3. Windows 專用 `.ezdict` 記憶體映射二進位格式設計

Linux 版依賴 `libime::TableBasedDictionary`。在 Windows 上，由於 TSF DLL 會被數十個應用程式同時載入，若每次載入都解析 26.5 萬行純文字會造成大量啟動延遲與重複記憶體佔用。

**推薦方案**：編譯為唯讀、對齊、零解析的 `.ezdict` 檔案，執行期直接透過 Win32 `CreateFileMappingW` + `MapViewOfFile` 映射進記憶體——**作業系統會自動讓所有行程共用同一份實體記憶體頁（Shared Physical Pages）**，開啟時間 < 1 毫秒。

### 建議檔案二進位佈局（Little-Endian）

```text
+-----------------------------------+
| Header (64 bytes)                 |
+-----------------------------------+
| CodeIndexEntry[codeCount]         |  <- 依 code 字串字典序排列，供 std::lower_bound 二分搜尋
+-----------------------------------+
| WordEntry[entryCount]             |  <- 依 CodeIndexEntry 分群，群內保持原始 dictIndex 順序
+-----------------------------------+
| ReverseCharEntry[reverseCount]    |  <- 依 UTF-32 字碼點升序排列，供 lookupCharCode() 二分搜尋
+-----------------------------------+
| StringPool (UTF-8, '\0' 結尾)     |  <- 存放所有編碼字串與詞條字串（去重後更省空間）
+-----------------------------------+
```

#### 建議結構定義（`#pragma pack` 或固定寬度整數）

```cpp
struct EzDictHeader {
    char     magic[8];          // "EZ75DICT"
    uint32_t version;           // 1
    uint32_t maxCodeLen;        // 6
    uint8_t  keyCodeBitmap[16]; // ASCII 0..127 bitset（128 bits = 16 bytes）
    uint32_t codeCount;         // 唯一編碼數
    uint32_t entryCount;        // 總詞條數
    uint32_t reverseCount;      // 反向單字索引數
    uint32_t reserved;
    uint64_t codeIndexOffset;
    uint64_t wordEntryOffset;
    uint64_t reverseIndexOffset;
    uint64_t stringPoolOffset;
    uint64_t stringPoolSize;
};

struct EzCodeIndexEntry {
    uint32_t codeStrOffset;     // 相對於 stringPoolOffset
    uint32_t firstEntryIdx;     // WordEntry 起始索引
    uint16_t entryCount;        // 該編碼對應的候選數量
    uint16_t codeLen;
};

struct EzWordEntry {
    uint32_t wordStrOffset;     // 相對於 stringPoolOffset
    uint32_t originalIndex;     // 原文字檔行序號（作為 CandidateRankItem::dictIndex）
};

struct EzReverseCharEntry {
    uint32_t codepoint;         // 單一 CJK 字元 UTF-32
    uint32_t codeStrOffset;     // 主編碼字串（非 '\' 開頭、len <= 4）
};
```

### 反向編碼選取規則（建立 `ReverseCharEntry` 時）
與 Linux 版 `EzEngine::lookupCharCode()` 與 `libime` 保持一致：
1. 僅針對單一 UTF-8 字元且為 CJK 漢字建立索引。
2. 排除 `\` 開頭（注音反查碼）與長度 `> 4` 的編碼。
3. 若同一字元有多個合法碼，優先選取第一個出現的非 `/` 短碼（先 1 碼、再 2 碼、否則取最先出現且長度 ≤ 4 者），確保與 `ez75-fcitx5` 的字根提示完全相同。

### 執行期動態自動學詞疊加（Runtime Auto-Phrase Overlay）
- `.ezdict` 本身為唯讀記憶體映射。
- `EzLearningStore::load()` 載入的 `P` 紀錄（以及執行期剛學會的新詞），另外存入記憶體中的 `std::unordered_map<std::string, std::vector<std::string>> autoOverlay_`。
- 查詢 `code_` 時合併：`.ezdict` 查詢結果（`flagPriority = 2`）＋ `autoOverlay_[code_]` 結果（`flagPriority = 1`），再統一交給 `EzLearningStore::sortCandidates()` 去重與排序。
- 針對 `ez75-zhuyin.ezdict` 採**延遲載入（Lazy Map）**：僅在使用者首次輸入 `\` 開頭編碼時才呼叫 `CreateFileMappingW` 映射。
