# `tsf/` — Windows Text Services Framework (TSF) 整合層（規劃中）

本目錄預留給 Windows 10 / 11 的 TSF COM DLL 與使用者介面實作，詳細規格請參閱：
- [../docs/ARCHITECTURE_WINDOWS.md](../docs/ARCHITECTURE_WINDOWS.md)
- [../docs/FUNCTIONAL_SPEC.md](../docs/FUNCTIONAL_SPEC.md)
- [../docs/ROADMAP.md](../docs/ROADMAP.md)

## 規劃模組清單
- `dllmain.cpp` / `class_factory.cpp`：`DllRegisterServer` / `DllUnregisterServer`、CLSID 與 Profile GUID 註冊（含 x64 / x86 與 Immersive / UWP 類別）
- `text_service.cpp`：`ITfTextInputProcessorEx`、`ITfThreadMgrEventSink`、`ITfDisplayAttributeProvider`
- `key_event_sink.cpp`：`ITfKeyEventSink`、Windows `VK_*` 與 `ToUnicodeEx` 按鍵轉換（對接 `EzCoreEngine`）
- `composition.cpp`：`ITfEditSession`、`ITfComposition` 預編輯組字與上屏
- `candidate_window.cpp`：Direct2D / DirectWrite 無焦點懸浮候選窗（`WS_EX_NOACTIVATE | WS_EX_TOOLWINDOW | WS_EX_TOPMOST`）、Per-Monitor DPI v2、`ITfContextView::GetTextExt` 游標定位與滑鼠點擊選字
- `lang_bar.cpp`：`ITfLangBarItemButton` 語言列圖示（中／英狀態與設定選單）
- `settings_dialog.cpp` / `config_store.cpp`：對應 `ez75-fcitx5` 全部 10 項設定的持久化與設定介面
