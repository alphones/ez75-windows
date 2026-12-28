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

add_library(eztsf SHARED
    guids.cpp
    dllmain.cpp
    class_factory.cpp
    register.cpp
    display_attribute.cpp
    composition.cpp
    text_service.cpp
    eztsf.def
)
target_include_directories(eztsf PRIVATE
    ${CMAKE_CURRENT_SOURCE_DIR}
)
target_link_libraries(eztsf PRIVATE
    eztsf_keys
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

add_dependencies(eztsf ezdict_data)
add_custom_command(TARGET eztsf POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:eztsf>/data"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${EZDICT_MAIN}"
            "$<TARGET_FILE_DIR:eztsf>/data/ez75-main.ezdict"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${EZDICT_ZHUYIN}"
            "$<TARGET_FILE_DIR:eztsf>/data/ez75-zhuyin.ezdict"
    COMMENT "Copying compiled .ezdict files next to eztsf.dll"
)
