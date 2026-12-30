# 輕鬆輸入法2027（Windows TSF 版 — `ez75-windows`）

基於與 Linux [ez75-fcitx5](https://github.com/alphones/ez75-fcitx5) 相同純 C++17 核心演算法與詞庫的 **Windows 10 / 11 Text Services Framework (TSF)** 輸入法專案。

本倉庫已完成 **M0 → M4 全里程碑**並於 **`v1.1`** 收斂為「**雙模式（經典逐字詞 ＋ 無空白連續流）＋ 單一統一合成詞庫 ＋ 離線台灣繁中語言模型**」架構：純 C++17 核心、`.ezdict` v2 / `.ezlm` 記憶體映射字典與語言模型、雙架構（x64 + x86 WOW64）TSF COM DLL、Direct2D / DirectWrite 候選窗（含精簡橫排即時預覽條）、原生設定介面、多行程學詞合併同步、AppContainer/UWP 權限方案、Inno Setup 安裝包與 GitHub Actions CI。

---

## 下載與安裝（GitHub Releases）

- **最新版本**：[GitHub Releases（最新版本）](https://github.com/alphones/ez75-windows/releases/latest)
- **所有版本**：[所有版本列表](https://github.com/alphones/ez75-windows/releases)

每個 Release 提供以下三個檔案：
- `Ez75-2027-Setup-<版本>.exe`（推薦）：Windows 10/11 雙架構（x64 + x86）安裝程式，自動註冊輸入法並設定 AppContainer 權限；升級可直接覆蓋安裝並保留個人學詞檔（`%LOCALAPPDATA%\Ez75\ez75-learning.tsv`）。
- `Ez75-2027-Portable-<版本>-win.zip`：免安裝壓縮檔（含 x64/x86 DLL、字典、`ezsettings.exe` 與 `setup_appcontainer_acl.ps1`）。
- `SHA256SUMS`：SHA-256 校驗清單（可於 PowerShell 執行 `Get-FileHash Ez75-2027-Setup-*.exe -Algorithm SHA256` 比對）。

---

## 目標平台與核心功能（`v1.1`）

- **目標系統**：Windows 10 / Windows 11（同時提供 **x64** 與 **x86 WOW64** TSF COM DLL，支援傳統 Win32、Electron、Chromium 與 UWP / AppContainer 應用程式）。
- **雙模式統一架構（共用單一 `ez75-main.ezdict` v2，約 `7.0 MiB`）**：
  - **經典逐字詞模式（`Off`）**：立即出字、支援 3／4 碼現代首碼縮寫詞（`FULL_CODE_BIT = 0`，碼長上限鎖定 4 碼）、動態以詞定字 Fallback，保留 `\` + `Space` →「的」與續打字根自動上屏節奏（純 1999 靜態 265,906 筆詞庫保存於 Git tag `v1.0.1`）。
  - **無空白連續流模式（`ContinuousStream`，預設）**：手機式免空白連打（`FULL_CODE_BIT = 1`，上限 10 碼），搭配離線台灣繁中語言模型（`ez75-lm.ezlm`，`152,168` 個 Unigram + `80,000` 筆 Bigram）執行 `K=8` Beam Viterbi 整句猜字；30 句基準測試達 **`25/30`（`83.33%`）整句命中、`96.35%` 字元正確率、平均延遲 `3.21 ms/sentence`**。
- **高速尾詞糾錯與現代標點**：
  - 組字中常駐精簡橫排候選條（最多 5 項，不搶佔 `0–9` 數字字根鍵）、`Space` 一鍵輪換並鎖定尾詞、`Down` 展開完整直排多頁窗、`Tab` / `Shift+Tab` 免離手跳段、`Alt+1..5` 或滑鼠點擊直接鎖字。
  - 無歧義快捷鍵 `Ctrl+,`（`，`）、`Ctrl+.`（`。`）、`Ctrl+;`（`；`）、`Ctrl+'`（`、`）與句尾 `!`（`！`）、`?`（`？`）自動整句上屏（待機時亦直接送出），並恢復 `...`（`…`）、`---`（`—`）、`()`（`（）`）、`[]`（`「」`）、`[[]]`（`『』`）、`<<>>`（`《》`）、`<>`（`〈〉`）。
- **其他完整功能**：
  - `13,007` 漢字（含 75 個增補台灣常見 Big5 缺字如「喆」），`\` 開頭大千式注音單字反查（`37,565` 筆，延遲載入）與單鍵 `\` →「的」、`\\` →「＼」共存（例如 `,i\6'bw` →「我的電腦」）。
  - 動態學詞排序（`MRU` / `Frequency` / `Off`）、上下文關聯排序（Bigram）、連續 2–4 字中文新詞自動學詞。
  - 大寫字母臨時英文混打模式（`GitHub` / `VSCode` 不必切換中英）、可選式字根反查提示（`Off` 預設 / `ReverseLookup` / `Always`）。
  - 完整原生設定介面＋Windows `ToggleKey`（支援左 `Shift` 單擊切換中／英與工作列 `中／英` 狀態指示）、跨平台相容 `ez75-learning.tsv` 匯入／匯出。

---

## 文件導覽

| 文件 | 說明 |
| :--- | :--- |
| [HANDOFF.md](HANDOFF.md) | 接手總覽、已就緒資源與不可破壞的設計不變量 |
| [docs/FUNCTIONAL_SPEC.md](docs/FUNCTIONAL_SPEC.md) | 完整功能規格書：KeyCode、四態輸入狀態機、排序、設定與 TSV 格式 |
| [docs/ARCHITECTURE_WINDOWS.md](docs/ARCHITECTURE_WINDOWS.md) | Windows TSF 系統架構、Direct2D UI、AppContainer 與多行程同步設計 |
| [docs/DICTIONARY_SPEC.md](docs/DICTIONARY_SPEC.md) | 詞庫與 `.ezdict` 記憶體映射二進位格式規格 |
| [docs/ROADMAP.md](docs/ROADMAP.md) | 分期開發路線圖（M0–M4）與驗收清單 |
| [docs/SYNC_SENTENCE_TO_FCITX5.md](docs/SYNC_SENTENCE_TO_FCITX5.md) | **最新 `v1.1` Linux 版 `ez75-fcitx5` 移植 Handoff 指引**（雙模式、統一合成詞庫、語言模型與授權合規） |
| [docs/SYNC_TO_FCITX5.md](docs/SYNC_TO_FCITX5.md) | 舊版 `v1.0.1` 經典詞庫反向同步紀錄（僅供參考） |

---

## 目錄結構

```text
ez75-windows/
├── .github/workflows/          # GitHub Actions CI (windows-ci.yml)
├── CMakeLists.txt              # CMake 建置（ezcore、ezdict_data、tsf、9 項 CTest）
├── core/                       # 純標準 C++17 核心（零 UI/TSF 依賴，支援 POSIX mmap）
│   ├── ezlearning.h / .cpp     # 學詞表、MRU/詞頻/Bigram、自動學新詞、TSV 讀寫與合併
│   ├── ezradical.h / .cpp      # 字根表、注音反查 preedit、臨時英文與以詞定字
│   ├── ezdict.h / .cpp         # MapViewOfFile / mmap 唯讀 .ezdict v1/v2 查詢與疊加層
│   ├── ezlm.h / .cpp           # MapViewOfFile / mmap 離線台灣繁中統計語言模型 (.ezlm)
│   ├── ezdecoder.h / .cpp      # K=8 Beam Viterbi 連續流解碼器與 LockedSpan
│   └── ezengine_core.h / .cpp  # 無平台依賴的雙模式狀態機（經典 / 連續流）
├── tsf/                        # Windows TSF COM DLL、Direct2D 候選窗與 ezsettings.exe
├── tools/                      # build_ezsynth.py、build_ezlm.py、build_ezdict.py、build_ico.py、ACL 腳本、發佈打包與 Inno Setup
├── tests/                      # 9 組 CTest 自動化測試（core / dict / lm / sentence / engine / COM / UI / sync）
├── data/                       # 純文字來源（ez75-chars.txt.gz、ez75-lm.txt.gz、ez75-zhuyin.txt.gz、ez75-big5-extra.txt）
└── icons/                      # 多解析度 PNG 圖示來源
```

---

## 快速建置與測試

### Windows（Visual Studio 2022 + CMake + Python 3.12）

```powershell
# x64 Release
cmake -S . -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure

# x86 Release (WOW64)
cmake -S . -B build-x86 -A Win32
cmake --build build-x86 --config Release
ctest --test-dir build-x86 -C Release --output-on-failure
```

### 一鍵打包發佈檔（安裝包 + 可攜壓縮檔 + `SHA256SUMS`）

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\build_release.ps1 -Version 1.1.0
```

產出位於 `dist/`：
- `Ez75-2027-Setup-1.1.0.exe`（Inno Setup 6 雙架構安裝程式）
- `Ez75-2027-Portable-1.1.0-win.zip`（免安裝封裝包）
- `SHA256SUMS`（SHA-256 校驗清單）

推送 `v*` tag（例如 `git tag -a v1.1.0 -m "Release v1.1.0" && git push origin v1.1.0`）會自動觸發 `.github/workflows/windows-ci.yml` 執行雙架構建置、測試與封裝，並自動發佈至 [GitHub Releases](https://github.com/alphones/ez75-windows/releases)。

---

## License

- **程式碼授權**：GNU General Public License v3.0（見 [LICENSE](LICENSE)）。
- **詞庫授權**：《輕鬆資訊「輕鬆輸入法大詞庫」公眾授權書》v1.0（見 [ezphrase.txt](ezphrase.txt)，原文隨附且禁止修改）。
- **修改紀錄與非官方聲明**：見 [NOTICE.md](NOTICE.md)（含詞庫修改歷程、第三方 `libchewing` 來源說明，以及「本專案為社群開源衍生實作，與輕鬆資訊企業社官方商業產品無關」聲明）。
