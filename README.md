# 輕鬆輸入法2027（Windows TSF 版 — `ez75-windows`）

基於與 Linux [ez75-fcitx5](https://github.com/alphones/ez75-fcitx5) 相同純 C++17 核心演算法與詞庫的 **Windows 10 / 11 Text Services Framework (TSF)** 輸入法專案。

本倉庫已完成**跨平台核心函式庫（`ezcore`）匯入、單元測試移植、純文字詞庫來源匯出，以及完整 Windows 架構與功能規格文件**，供 Windows 開發端接手實作 TSF COM DLL、Direct2D 候選窗與安裝程式。

---

## 目標平台與功能對齊

- **目標系統**：Windows 10 / Windows 11（同時提供 **x64** 與 **x86 WOW64** TSF COM DLL，支援傳統 Win32、Electron、Chromium 與 UWP / AppContainer 應用程式）。
- **功能對齊（100% 相容 `ez75-fcitx5` `f05113a`）**：
  - 原裝輕鬆字頻順序（265,811 筆主字典）＋ 動態以詞定字 Fallback
  - 動態學詞排序（`MRU` / `Frequency` / `Off`）與上下文關聯排序（Bigram）
  - 連續 2–4 字中文新詞自動學詞（依輕鬆詞組規則產碼並即時生效）
  - `\` 開頭大千式注音單字反查（37,377 筆注音對照）
  - 大寫字母臨時英文混打模式（`GitHub` / `VSCode` 不必切換中英）
  - 可選式字根反查提示（`Off` 預設 / `ReverseLookup` / `Always`）
  - 完整 10 項使用者設定與跨平台相容的 `ez75-learning.tsv` 學詞格式

---

## 文件導覽（接手必讀）

| 文件 | 說明 |
| :--- | :--- |
| [HANDOFF.md](HANDOFF.md) | **接手總覽**：已就緒資源、不可破壞的設計不變量、建議讀取順序與首個里程碑（M0） |
| [docs/FUNCTIONAL_SPEC.md](docs/FUNCTIONAL_SPEC.md) | **完整功能規格書**：KeyCode、四態輸入狀態機、排序與自動學新詞、10 項設定與 TSV 格式 |
| [docs/ARCHITECTURE_WINDOWS.md](docs/ARCHITECTURE_WINDOWS.md) | **Windows TSF 系統架構**：分層解耦設計、TSF COM 介面、Direct2D 候選窗、AppContainer 沙盒與除錯 |
| [docs/DICTIONARY_SPEC.md](docs/DICTIONARY_SPEC.md) | **詞庫與 `.ezdict` 二進位格式規格**：來源結構、`MapViewOfFile` 零解析索引設計與效能要求 |
| [docs/ROADMAP.md](docs/ROADMAP.md) | **分期開發路線圖（M0–M4）**：各階段交付項目、CTest 驗收標準與人工實測清單 |

---

## 目錄結構

```text
ez75-windows/
├── CMakeLists.txt              # CMake 建置（目前已包含 ezcore + CTest；預留 WIN32 TSF/tools 區塊）
├── HANDOFF.md                  # 跨工具／跨主機接手指南
├── LICENSE                     # GNU General Public License v3.0
├── README.md                   # 本文件
├── core/                       # 純標準 C++17 核心（零框架依賴，已通過單元測試）
│   ├── ezlearning.h / .cpp     # 兩層雜湊學詞表、MRU/詞頻/Bigram、自動學新詞、TSV 讀寫
│   └── ezradical.h / .cpp      # 字根表、注音反查 preedit、臨時英文判斷、以詞定字與提示格式化
├── tests/                      # CTest 單元測試
│   ├── test_learning.cpp
│   └── test_radical.cpp
├── data/                       # 純文字詞庫來源（已由 ez75-fcitx5 最新字典完整匯出）
│   ├── ez75-main.txt.gz        # 265,811 筆主字典（含 3 行標頭共 265,814 行）
│   ├── ez75-zhuyin.txt.gz      # 37,377 筆單字注音反查字典（含 3 行標頭共 37,380 行）
│   └── ez75-modern-extra.txt   # 台灣現代詞彙、現行行政區與標點補充表
├── docs/                       # Windows 開發規格與架構文件
├── icons/                      # 輸入法圖示（16/22/24/48/64 PNG）
├── tsf/                        # [規劃中] Windows TSF COM DLL、Direct2D 候選窗與設定介面
└── tools/                      # [規劃中] .ezdict 編譯器、.ico 產生器與安裝包腳本
```

---

## 快速建置與測試 `ezcore`

### Windows（Visual Studio 2022 / MSVC + CMake）

```powershell
cmake -B build -A x64
cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
```

### Linux / macOS（驗證跨平台核心）

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build -j
ctest --test-dir build --output-on-failure
```

---

## License

GNU General Public License v3.0（見 [LICENSE](LICENSE)）。
