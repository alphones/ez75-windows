# 輕鬆輸入法2027（Windows TSF 版 — `ez75-windows`）

基於與 Linux [ez75-fcitx5](https://github.com/alphones/ez75-fcitx5) 相同純 C++17 核心演算法與詞庫的 **Windows 10 / 11 Text Services Framework (TSF)** 輸入法專案。

本倉庫已完成 **M0 → M4 全里程碑實作**：純 C++17 核心、`.ezdict` 記憶體映射字典、雙架構（x64 + x86 WOW64）TSF COM DLL、Direct2D / DirectWrite 候選窗、原生設定介面、多行程學詞合併同步、AppContainer/UWP 權限方案、Inno Setup 安裝包與 GitHub Actions CI。

---

## 目標平台與功能對齊

- **目標系統**：Windows 10 / Windows 11（同時提供 **x64** 與 **x86 WOW64** TSF COM DLL，支援傳統 Win32、Electron、Chromium 與 UWP / AppContainer 應用程式）。
- **功能對齊（100% 相容 `ez75-fcitx5` `f05113a`）**：
  - 原裝輕鬆字頻順序（265,811 筆主字典）＋ 動態以詞定字 Fallback
  - 動態學詞排序（`MRU` / `Frequency` / `Off`）與上下文關聯排序（Bigram）
  - 連續 2–4 字中文新詞自動學詞（依輕鬆詞組規則產碼並即時生效）
  - `\` 開頭大千式注音單字反查（37,377 筆注音對照，延遲載入）
  - 大寫字母臨時英文混打模式（`GitHub` / `VSCode` 不必切換中英）
  - 可選式字根反查提示（`Off` 預設 / `ReverseLookup` / `Always`）
  - 完整 10 項使用者設定＋Windows `ToggleKey`、跨平台相容 `ez75-learning.tsv` 匯入／匯出

---

## 文件導覽

| 文件 | 說明 |
| :--- | :--- |
| [HANDOFF.md](HANDOFF.md) | 接手總覽、已就緒資源與不可破壞的設計不變量 |
| [docs/FUNCTIONAL_SPEC.md](docs/FUNCTIONAL_SPEC.md) | 完整功能規格書：KeyCode、四態輸入狀態機、排序、設定與 TSV 格式 |
| [docs/ARCHITECTURE_WINDOWS.md](docs/ARCHITECTURE_WINDOWS.md) | Windows TSF 系統架構、Direct2D UI、AppContainer 與多行程同步設計 |
| [docs/DICTIONARY_SPEC.md](docs/DICTIONARY_SPEC.md) | 詞庫與 `.ezdict` 記憶體映射二進位格式規格 |
| [docs/ROADMAP.md](docs/ROADMAP.md) | 分期開發路線圖（M0–M4）與驗收清單 |

---

## 目錄結構

```text
ez75-windows/
├── .github/workflows/          # GitHub Actions CI (windows-ci.yml)
├── CMakeLists.txt              # CMake 建置（ezcore、ezdict_data、tsf、7 項 CTest）
├── core/                       # 純標準 C++17 核心（零 UI/TSF 依賴）
│   ├── ezlearning.h / .cpp     # 學詞表、MRU/詞頻/Bigram、自動學新詞、TSV 讀寫與合併
│   ├── ezradical.h / .cpp      # 字根表、注音反查 preedit、臨時英文與以詞定字
│   ├── ezdict.h / .cpp         # MapViewOfFile / mmap 唯讀 .ezdict 查詢與疊加層
│   └── ezengine_core.h / .cpp  # 無平台依賴的四態狀態機
├── tsf/                        # Windows TSF COM DLL、Direct2D 候選窗與 ezsettings.exe
├── tools/                      # build_ezdict.py、build_ico.py、ACL 腳本、發佈打包與 Inno Setup
├── tests/                      # 7 組 CTest 自動化測試（core / dict / engine / COM / UI / sync）
├── data/                       # 純文字詞庫來源（ez75-main.txt.gz、ez75-zhuyin.txt.gz）
└── icons/                      # 多解析度 PNG 圖示來源
```

---

## 快速建置與測試

### Windows（Visual Studio 2022 + CMake + Python 3.12）

```powershell
# x64 Release
cmake -S . -B build -G "Visual Studio 17 2022" -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure

# x86 Release (WOW64)
cmake -S . -B build-x86 -G "Visual Studio 17 2022" -A Win32
cmake --build build-x86 --config Release
ctest --test-dir build-x86 -C Release --output-on-failure
```

### 一鍵打包發佈檔（安裝包 + 可攜壓縮檔 + `SHA256SUMS`）

```powershell
powershell -ExecutionPolicy Bypass -File .\tools\build_release.ps1 -Version 1.0.0
```

產出位於 `dist/`：
- `Ez75-2027-Setup-1.0.0.exe`（Inno Setup 6 雙架構安裝程式）
- `Ez75-2027-Portable-1.0.0-win.zip`（免安裝封裝包）
- `SHA256SUMS`（SHA-256 校驗清單）

---

## License

GNU General Public License v3.0（見 [LICENSE](LICENSE)）。
