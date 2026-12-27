# `tools/` — 字典編譯與封裝工具（規劃中）

本目錄預留給建置時期的工具腳本與打包設定，詳細規格請參閱：
- [../docs/DICTIONARY_SPEC.md](../docs/DICTIONARY_SPEC.md)
- [../docs/ROADMAP.md](../docs/ROADMAP.md)

## 規劃工具清單
- `build_ezdict.py` / `ezdict_compiler.cpp`：將 `../data/ez75-main.txt.gz` 與 `../data/ez75-zhuyin.txt.gz` 編譯為 Windows `MapViewOfFile` 唯讀二進位索引檔（`.ezdict`），嚴格保留原裝字頻順序與反向單字編碼索引
- `build_ico.py`：由 `../icons/hicolor/*/apps/fcitx-easy-large.png` 合成多解析度 `ez75.ico` 供 DLL 資源與安裝程式使用
- `installer/`：Inno Setup（`.iss`）或 WiX Toolset（`.wxs`）雙架構（x64 + x86 WOW64）安裝包腳本，含 `ALL APPLICATION PACKAGES` 權限與 `regsvr32` 註冊邏輯
