set(EZ75_ICO "${CMAKE_CURRENT_BINARY_DIR}/ez75.ico")
set(EZ75_ICO_SCRIPT "${CMAKE_SOURCE_DIR}/tools/build_ico.py")
set(EZ75_ICON_SOURCES
    "${CMAKE_SOURCE_DIR}/icons/hicolor/16x16/apps/fcitx-easy-large.png"
    "${CMAKE_SOURCE_DIR}/icons/hicolor/22x22/apps/fcitx-easy-large.png"
    "${CMAKE_SOURCE_DIR}/icons/hicolor/24x24/apps/fcitx-easy-large.png"
    "${CMAKE_SOURCE_DIR}/icons/hicolor/48x48/apps/fcitx-easy-large.png"
    "${CMAKE_SOURCE_DIR}/icons/hicolor/64x64/apps/fcitx-easy-large.png"
)

add_custom_command(
    OUTPUT "${EZ75_ICO}"
    COMMAND "${Python3_EXECUTABLE}" "${EZ75_ICO_SCRIPT}"
            -o "${EZ75_ICO}"
            ${EZ75_ICON_SOURCES}
    DEPENDS "${EZ75_ICO_SCRIPT}" ${EZ75_ICON_SOURCES}
    COMMENT "Generating multi-resolution ez75.ico"
    VERBATIM
)
add_custom_target(ez75_icon ALL DEPENDS "${EZ75_ICO}")

add_library(eztsf_keys STATIC
    key_translator.cpp
)
target_include_directories(eztsf_keys PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(eztsf_keys PUBLIC
    ezcore
    user32
)

add_library(eztsf_storage STATIC
    config_store.cpp
    learning_sync.cpp
)
target_include_directories(eztsf_storage PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(eztsf_storage PUBLIC
    ezcore
    advapi32
    shell32
    ole32
)
target_compile_definitions(eztsf_storage PRIVATE
    UNICODE
    _UNICODE
)

add_library(eztsf_ui STATIC
    window_layout.cpp
    candidate_window.cpp
)
target_include_directories(eztsf_ui PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(eztsf_ui PUBLIC
    ezcore
    d2d1
    dwrite
    dwmapi
    user32
    gdi32
    advapi32
)
target_compile_definitions(eztsf_ui PRIVATE
    UNICODE
    _UNICODE
)

add_library(eztsf SHARED
    guids.cpp
    dllmain.cpp
    class_factory.cpp
    register.cpp
    display_attribute.cpp
    composition.cpp
    lang_bar.cpp
    text_service.cpp
    eztsf.rc
    eztsf.def
)
target_include_directories(eztsf PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
)
target_link_libraries(eztsf PRIVATE
    eztsf_keys
    eztsf_storage
    eztsf_ui
    ezcore
    ole32
    oleaut32
    advapi32
    user32
    shell32
    uuid
)
target_compile_definitions(eztsf PRIVATE
    UNICODE
    _UNICODE
)

add_dependencies(eztsf ezdict_data ez75_icon)
add_custom_command(TARGET eztsf POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:eztsf>/data"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${EZDICT_MAIN}"
            "$<TARGET_FILE_DIR:eztsf>/data/ez75-main.ezdict"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${EZDICT_ZHUYIN}"
            "$<TARGET_FILE_DIR:eztsf>/data/ez75-zhuyin.ezdict"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${EZDICT_LM}"
            "$<TARGET_FILE_DIR:eztsf>/data/ez75-lm.ezlm"
    COMMENT "Copying compiled .ezdict and .ezlm files next to eztsf.dll"
)

add_executable(ezsettings WIN32
    settings_app/ezsettings.cpp
    settings_app/ezsettings.rc
)
target_include_directories(ezsettings PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
    ${CMAKE_CURRENT_BINARY_DIR}
)
target_link_libraries(ezsettings PRIVATE
    eztsf_storage
    ezcore
    comctl32
    comdlg32
    gdi32
    user32
    shell32
    advapi32
    ole32
)
target_compile_definitions(ezsettings PRIVATE
    UNICODE
    _UNICODE
)
add_dependencies(ezsettings ez75_icon)
