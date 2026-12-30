# 反向同步 Handoff：`ez75-windows` → `ez75-fcitx5`

本文件提供 Linux 端（或跨主機 Agent）將 **`ez75-windows`（`v1.0.1`）** 已完成的授權合規檔案與 75 個台灣常見 Big5 缺字增補，精準反向同步回 [`alphones/ez75-fcitx5`](https://github.com/alphones/ez75-fcitx5) 的完整交接指引。

---

## 1. 同步範圍與基準資訊

- **來源倉庫**：`https://github.com/alphones/ez75-windows`（Tag：`v1.0.1` / commit `85ad6a0`）
- **目標倉庫**：`https://github.com/alphones/ez75-fcitx5`（`main` 分支）
- **同步內容（2 項變更）**：
  1. **授權合規（commit [`b94b333`](https://github.com/alphones/ez75-windows/commit/b94b333)）**：
     - 補齊《輕鬆資訊「輕鬆輸入法大詞庫」公眾授權書》v1.0 原文 `ezphrase.txt`（一字未改）。
     - 新增 `NOTICE.md`（原著作權聲明、詞庫修改紀錄與責任自負聲明、`libchewing` 獨立來源區隔、與輕鬆資訊企業社官方商業產品無關聲明）。
     - 於主詞庫純文字來源檔頭加入 `#` 註解修改聲明（符合授權書第 2(a) 條）。
  2. **台灣常見 Big5 缺字精選補齊（commit [`85ad6a0`](https://github.com/alphones/ez75-windows/commit/85ad6a0)）**：
     - 新增 **75 個**不重複單漢字（人名 15 ＋ 地名 7 ＋ 日常／招牌異體 53），包含「**喆**」（輕鬆碼 `gr`、注音碼 `\5k6` / `\5k`）。
     - 合計新增 **95 筆主字典條目**（`265,811 → 265,906`）與 **188 筆注音反查條目**（`37,377 → 37,565`），單漢字數由 `13,077 → 13,152`。

---

## 2. 需自 `ez75-windows` 複製的 3 個來源檔案

| 來源檔案（`ez75-windows`） | 直接下載連結 | 目標路徑（`ez75-fcitx5`） | 處理方式 |
| :--- | :--- | :--- | :--- |
| [../ezphrase.txt](../ezphrase.txt) | https://raw.githubusercontent.com/alphones/ez75-windows/v1.0.1/ezphrase.txt | `ezphrase.txt` | **原封不動複製（嚴禁修改任何字元，含全形空白與 `＜全文完＞`）** |
| [../NOTICE.md](../NOTICE.md) | https://raw.githubusercontent.com/alphones/ez75-windows/v1.0.1/NOTICE.md | `NOTICE.md` | 複製後將 Windows 檔名／路徑改為 Linux 對應名稱（`ez75-merged.txt.gz`、`ez75-ov-ori.main.dict`、`ez75-zhuyin.dict`、`scripts/build_dict.py`、`scripts/build_zhuyin_dict.py`、`src/`） |
| [../data/ez75-big5-extra.txt](../data/ez75-big5-extra.txt) | https://raw.githubusercontent.com/alphones/ez75-windows/v1.0.1/data/ez75-big5-extra.txt | `ez75-big5-extra.txt` | 與既有 `ez75-modern-extra.txt` 同層；格式為 `<單字>\t<輕鬆碼(空白分隔)>\t<大千注音碼(空白分隔)>\t<說明>` |

---

## 3. `ez75-fcitx5` 端修改步驟

### 步驟 A — 在 `ez75-merged.txt.gz` 檔頭補入修改聲明（授權書第 2(a) 條）
- 在 `KeyCode=` 之前插入 `#` 註解行，載明：
  - 原著作權人：Copyright (C) Mar 1, 1999 輕鬆資訊企業社（統一編號：70942237）
  - 授權條款：GNU GPL v2 或更新版本（本專案依 GPLv3 釋出，見 `LICENSE`）及《輕鬆資訊「輕鬆輸入法大詞庫」公眾授權書》v1.0（見 `ezphrase.txt`）
  - 修改歷程（日期與內容摘要，含本次增補 75 個台灣常見 Big5 缺字）
  - 責任自負與非官方聲明
- **`libime_tabledict` 相容性注意**：
  - `scripts/build_dict.py` 產生餵給 `libime_tabledict` 的暫存檔 `tmp_txt` 時，僅寫出 `KeyCode=...`、`Length=6`、`[Data]` 與資料行（不會將 `#` 註解傳給 `libime_tabledict`）；但請確認 `build_dict.py` 讀取 `ez75-merged.txt.gz` 時有正確略過 `[Data]` 之前的 `#` 行。
  - `scripts/build_zhuyin_dict.py` 的 `load_ez_chars_and_freq()` 已以 `line == "[Data]"` 作為資料起點，會自動略過 `#` 檔頭。

### 步驟 B — 在 `scripts/build_dict.py` 整合 `ez75-big5-extra.txt`
1. 新增常數：`BIG5_EXTRA_TXT = ROOT / "ez75-big5-extra.txt"`。
2. 讀取 `BIG5_EXTRA_TXT`（略過空行與 `#` 行），以 `\t` 分割取第 1 欄（`<單字>`）與第 2 欄（`<輕鬆碼>`，以空白分割）。
3. 驗證每個碼字元皆屬於 `KEYCODE_SET`，並跳過已存在於 `valid_for_dict` 的 `(code, word)` 配對。
4. **嚴格附加於 `valid_for_dict`（`[Data]`）尾端**，絕不可重新排序既有同碼條目（確保原裝字頻順序與 `gr[0] == "吉"` 不變）。
5. 執行 `python3 scripts/build_dict.py` 重編 `ez75-ov-ori.main.dict`（預期條目數：`265,811 → 265,906`，+95 筆；單漢字 `13,077 → 13,152`，+75 字）。

### 步驟 C — 在 `scripts/build_zhuyin_dict.py` 整合 `ez75-big5-extra.txt`
- 因 `libchewing3` 詞庫亦以 Big5 為主，無法自動涵蓋「喆」等缺字：
  1. 在 `entries` 產生完畢、寫入 `tmp_txt` 交給 `libime_tabledict` 之前，讀取 `ROOT / "ez75-big5-extra.txt"` 第 1 欄（`<單字>`）與第 3 欄（`<大千注音碼>`，已含 `\` 前綴，以空白分割）。
  2. 以既有 `(code, word)` 集合去重後，**附加於 `entries` 尾端**，再交由 `libime_tabledict` 編譯 `ez75-zhuyin.dict`。
  3. 預期條目數：`37,377 → 37,565`（+188 筆）。

### 步驟 D — 封裝腳本與說明文件同步
1. **`scripts/package_release.sh`**：將 `"ezphrase.txt"`、`"NOTICE.md"`（以及 `"LICENSE"`，若尚未納入）加入 `REQUIRED_FILES` 陣列，確保每個 `.tar.gz` 發佈包皆隨附原始授權書（符合 `ezphrase.txt` 第 1 條）。
2. **`README.md`**：
   - 更新 `License` 區塊連結 `LICENSE`（GPLv3）、`ezphrase.txt`、`NOTICE.md`，並加註「本專案為社群開源衍生實作，與輕鬆資訊企業社官方商業產品無關」。
   - 更新目錄結構（補上 `ez75-big5-extra.txt`、`ezphrase.txt`、`NOTICE.md`）與字典條目數（`265,906` / `37,565`）。
3. **`HANDOFF.md`**：於近期演進表格補上本次自 `ez75-windows` `v1.0.1` 同步的紀錄。

---

## 4. 不可破壞的設計不變量（Invariants）

- **嚴禁修改 `ezphrase.txt` 任何字元**（授權書前言明文禁止修改）。
- **嚴禁重新排序既有同碼條目**（例如 `gr` 首位必須維持 `吉`，`喆` 附加於後）。
- 保留 `/` 筆劃碼（2,338 筆）、3 碼符號碼（27 筆）、動態以詞定字 Fallback。
- 保留 `RadicalHintMode` 預設 `Off`（`\` 反查候選旁不內嵌 `[code]`）。
- 保留 `ez75-learning.tsv` 跨平台相容格式（`U`/`B`/`P`）。
- 保留內部 ID `ez75` / `ez75table` 與對外顯示名稱「輕鬆輸入法2027」。

---

## 5. Linux 端驗證檢查清單

- [ ] `python3 scripts/build_dict.py` 成功，主字典條目數為 **`265,906`**（單漢字 `13,152`）。
- [ ] `python3 scripts/build_zhuyin_dict.py` 成功，注音字典條目數為 **`37,565`**。
- [ ] `cmake --build build` 與 `ctest --test-dir build --output-on-failure` 全數通過（建議在單元測試補驗 `gr[0] == "吉"`、`gr` 含 `喆`、`\5k6` 與 `\5k` 含 `喆`）。
- [ ] `nm -D ez75table.so | grep fcitx_addon_factory_instance` 確認匯出符號存在。
- [ ] `./scripts/package_release.sh` 產出的 `.tar.gz` 內含 `ezphrase.txt` 與 `NOTICE.md`。
- [ ] 提示使用者自行執行 `sudo ./deploy.sh`（Agent 不可執行互動式 `sudo`），並於實機驗證 `gr` 與 `\5k6` 可正常輸出「喆」。
