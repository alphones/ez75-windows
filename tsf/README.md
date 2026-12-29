# `tsf/` — Windows Text Services Framework (TSF) 整合層

本目錄實作 Windows 10 / 11 的 TSF COM DLL（`eztsf.dll`，x64 + x86 WOW64）與原生設定工具（`ezsettings.exe`），詳細規格請參閱：
- [../docs/ARCHITECTURE_WINDOWS.md](../docs/ARCHITECTURE_WINDOWS.md)
- [../docs/FUNCTIONAL_SPEC.md](../docs/FUNCTIONAL_SPEC.md)
- [../docs/ROADMAP.md](../docs/ROADMAP.md)

## 模組清單
- `guids.h` / `guids.cpp`：CLSID、Profile GUID、DisplayAttribute GUID、LangBar GUID
- `dllmain.h` / `dllmain.cpp`、`class_factory.h` / `class_factory.cpp`、`eztsf.def`：In-Proc COM Server 與執行緒安全引用計數
- `register.h` / `register.cpp`：`DllRegisterServer` / `DllUnregisterServer`、註冊 `zh-TW` Profile 與 Windows 10/11 必備 TSF 類別（含 `IMMERSIVESUPPORT`、`SYSTRAYSUPPORT`）
- `utf_util.h`：UTF-8 ↔ UTF-16 轉換、WOW64 雙架構字典路徑、AppContainer 偵測與共用資料目錄解析
- `key_translator.h` / `key_translator.cpp`：`ToUnicodeEx`（不破壞 dead-key）、`Alt+數字`、Numpad、`ShiftTapDetector`
- `display_attribute.h` / `display_attribute.cpp`：組字虛線底線樣式
- `composition.h` / `composition.cpp`：`ITfEditSession`（Sync→Async fallback）、組字起迄、上屏與 `GetTextExt` 游標定位
- `window_layout.h` / `window_layout.cpp`：Per-Monitor DPI 查詢、螢幕邊界翻轉與副螢幕負座標 clamping
- `candidate_window.h` / `candidate_window.cpp`：Direct2D / DirectWrite 無焦點懸浮候選窗（淺／深色主題、圓角、hover 與滑鼠點擊選字）
- `lang_bar.h` / `lang_bar.cpp`：`ITfLangBarItemButton` 語言列圖示（`中`/`英` 狀態與右鍵「設定...」選單）
- `config_store.h` / `config_store.cpp`：零外部依賴 JSON 設定存取（全部 10 項核心設定 + `ToggleKey`、熱重載）
- `learning_sync.h` / `learning_sync.cpp`：Named Mutex、`FILETIME` 合併、`MoveFileExW` 原子替換與 AppContainer ACL 輔助
- `text_service.h` / `text_service.cpp`：整合 `EzCoreEngine`、`CandidateWindow`、`EzLangBarButton`、`config_store` 與 `learning_sync`
- `settings_app/ezsettings.cpp` / `ezsettings.rc`：原生 Win32 DPI-aware 設定視窗（含學詞統計與 TSV 匯入／匯出）
