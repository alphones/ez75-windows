# `tools/` — 字典編譯、圖示合成與安裝封裝工具

本目錄包含建置時期與發佈封裝工具，詳細規格請參閱：
- [../docs/DICTIONARY_SPEC.md](../docs/DICTIONARY_SPEC.md)
- [../docs/ROADMAP.md](../docs/ROADMAP.md)

## 工具清單
- [build_ezdict.py](build_ezdict.py)：將 `../data/ez75-main.txt.gz` 與 `../data/ez75-zhuyin.txt.gz` 編譯為 Windows `MapViewOfFile` 唯讀二進位索引檔（`.ezdict`），嚴格保留原裝字頻順序與反向單字編碼索引
- [build_ico.py](build_ico.py)：由 `../icons/hicolor/*/apps/fcitx-easy-large.png` 合成多解析度 `ez75.ico`（16/22/24/48/64px）供 DLL、設定工具與安裝程式使用
- [setup_appcontainer_acl.ps1](setup_appcontainer_acl.ps1)：設定 `ALL APPLICATION PACKAGES`（`S-1-15-2-1`）讀取字典與讀寫使用者資料目錄權限（支援 Edge、Windows Terminal、UWP）
- [build_release.ps1](build_release.ps1)：一鍵建置雙架構（x64 + x86）、執行 7/7 CTest、打包 Portable ZIP、編譯 Inno Setup 安裝檔並產生 `SHA256SUMS`
- `installer/ez75-setup.iss`：Inno Setup 6 雙架構安裝腳本（含舊版鎖定 DLL 改名升級、延遲刪除、保留使用者學詞檔與自動註冊 `regsvr32`）

## 自動發佈與下載
推送 `v*` tag 時，`.github/workflows/windows-ci.yml` 會自動執行 `build_release.ps1` 並將 `Ez75-2027-Setup-*.exe`、`Ez75-2027-Portable-*-win.zip` 與 `SHA256SUMS` 發佈至 [GitHub Releases](https://github.com/alphones/ez75-windows/releases)。
