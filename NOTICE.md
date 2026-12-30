# NOTICE — 授權聲明、詞庫修改紀錄與第三方來源

本文件彙整 **輕鬆輸入法2027（`ez75-windows`）** 所使用之詞庫原著作權聲明、修改歷程、獨立著作／第三方來源區隔，以及非官方聲明。

---

## 1. 原詞庫著作權與授權聲明

- **原著作權人**：輕鬆資訊企業社（統一編號：70942237，負責人：高衡緒），Copyright (C) Mar 1, 1999。
- **適用授權**：
  - 《輕鬆資訊「輕鬆輸入法大詞庫」公眾授權書》版本 1.0（公布日期：Oct 23, 1999），完整原文見 [ezphrase.txt](ezphrase.txt)（禁止修改）。
  - GNU General Public License（GPL）第二版或任何更新版本（本專案依 **GPLv3** 釋出，完整全文見 [LICENSE](LICENSE)）。

---

## 2. 詞庫修改紀錄與責任自負聲明（依公眾授權書第 2(a) 條）

- **上游來源**：社群開源專案 `alphones/ez75-fcitx5`（源自早年依《輕鬆資訊「輕鬆輸入法大詞庫」公眾授權書》釋出之大詞庫）。
- **修改歷程**：
  - `2026-12`（`ez75-fcitx5`）：還原原裝同碼字頻順序、增補台灣現代常用詞彙／現行行政區與標點（[data/ez75-modern-extra.txt](data/ez75-modern-extra.txt)）、移除靜態冗餘切字與 179 筆孤兒切字條目（保留 265,811 筆，改採執行期動態以詞定字）。
  - `2026-12-28`（`ez75-windows`）：轉換為 UTF-8 純文字 gzip 來源檔 `data/ez75-main.txt.gz`（已於 `v1.1` 自 `main` 退役，完整保存於 Git tag `v1.0.1`），並由 [tools/build_ezdict.py](tools/build_ezdict.py) 編譯為 Windows 唯讀記憶體映射格式 `ez75-main.ezdict`。
  - `2026-12-30`（`ez75-windows`）：於 `data/ez75-main.txt.gz` 檔案標頭加入授權與修改聲明，並於專案根目錄與所有發佈安裝包／可攜壓縮檔隨附原始 [ezphrase.txt](ezphrase.txt) 與本檔案。
  - `2026-12-30`（`ez75-windows`）：增補 75 個台灣常見 Big5 缺字（見 [data/ez75-big5-extra.txt](data/ez75-big5-extra.txt)，含「喆」等人名／地名／招牌／異體字）至 `data/ez75-main.txt.gz`（`265,811 → 265,906` 筆）與 [data/ez75-zhuyin.txt.gz](data/ez75-zhuyin.txt.gz)（`37,377 → 37,565` 筆）尾端，保留原裝同碼字頻順序。
  - `2026-12-31`（`ez75-windows` `v1.1`）：抽出純 1–2 碼單字表 [data/ez75-chars.txt.gz](data/ez75-chars.txt.gz)（`14,393` 筆配對、`13,007` 個漢字；將 Big5 第二字面 `xx`／`x` 補碼正規化為 2 碼，並保留單鍵 `\` →「的」、`\\` →「＼」與恢復現代全形標點 `...`/`---`/`()`/`[]`/`[[]]`/`<<>>`/`<>`），搭配獨立離線語言模型 [data/ez75-lm.txt.gz](data/ez75-lm.txt.gz)（`152,168` 個 Unigram 與 `80,000` 筆 Bigram），於建置期由 [tools/build_ezsynth.py](tools/build_ezsynth.py) 統一合成 `ez75-main.ezdict` v2（以 `FULL_CODE_BIT` 區隔全碼連續流詞條與經典 3／4 碼首碼縮寫詞），並退役舊版 1999 靜態 `data/ez75-main.txt.gz`（仍保留於 Git tag `v1.0.1`）。
- **責任自負聲明**：上述增補、刪減、編碼調整與格式轉換均由本專案維護者自負求證責任；若因求證不確實導致任何錯誤，概與原著作權人「輕鬆資訊企業社」無涉，不應損及原著作權人聲譽。

---

## 3. 獨立著作、第三方來源與非官方聲明（依公眾授權書第 2 條末段及附註第 4 點）

- **非官方聲明**：本專案（輕鬆輸入法2027／`ez75-windows`）為社群開源衍生實作，**與輕鬆資訊企業社官方商業產品無任何從屬、代言或合作關係**。GPL 授權範圍依 [ezphrase.txt](ezphrase.txt) 僅限原釋出大詞庫及其衍生修改物，不及於輕鬆資訊企業社其他商業軟體產品。
- **注音反查字典**：[data/ez75-zhuyin.txt.gz](data/ez75-zhuyin.txt.gz)（37,565 筆，含 75 個增補 Big5 缺字對照）係由 `libchewing`（LGPL-2.1-or-later）詞庫資料產生之獨立檔案，與輕鬆資訊大詞庫分離存放與編譯。
- **純 1–2 碼單字表與統一合成詞庫（`v1.1`）**：[data/ez75-chars.txt.gz](data/ez75-chars.txt.gz)（`14,393` 筆配對、`13,007` 個漢字）係自 `data/ez75-main.txt.gz`（完整保存於 Git tag `v1.0.1`）抽出之單字 1–2 碼字表（依公眾授權書第 2(a) 條註明：將 Big5 第二字面人為 `xx`／`x` 補碼正規化還原為 2 碼，保留單鍵 `\` →「的」、`\\` →「＼」，並恢復常用全形標點）；編譯期產物 `ez75-main.ezdict` v2 由 [tools/build_ezsynth.py](tools/build_ezsynth.py) 直接將該單字表與 [data/ez75-lm.txt.gz](data/ez75-lm.txt.gz) 現代詞彙統一合成（以 `FULL_CODE_BIT` 旗標區隔全碼連續流長詞與經典 3／4 碼首碼縮寫詞），舊版靜態 `data/ez75-main.txt.gz` 已於 `v1.1` 自 `main` 退役。
- **離線繁中語言模型**：[data/ez75-lm.txt.gz](data/ez75-lm.txt.gz)（編譯產物 `ez75-lm.ezlm`）為整句自動猜字所使用之獨立詞頻／轉移機率統計模型，資料來源為 `openvanilla/McBopomofo`（MIT License，`Source/Data/phrase.occ`）與 `rime/rime-essay`（LGPL-3.0，`essay.txt`），與輕鬆資訊大詞庫分離存放與編譯。
- **本專案程式碼**：`core/`、`tsf/`、`tools/`、`tests/` 為本專案獨立撰寫之自由軟體，依 [LICENSE](LICENSE)（GNU GPLv3）授權。
