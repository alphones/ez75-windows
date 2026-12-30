cmake_minimum_required(VERSION 3.16)
project(ez75windows VERSION 1.1.0 LANGUAGES CXX)

if (NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)

if (MSVC)
    add_compile_options(/utf-8 /W4)
else()
    add_compile_options(-Wall -Wextra)
endif()

# Cross-platform pure C++17 core (zero UI/TSF framework dependencies)
add_library(ezcore STATIC
    core/ezlearning.cpp
    core/ezradical.cpp
    core/ezdict.cpp
    core/ezlm.cpp
    core/ezdecoder.cpp
    core/ezengine_core.cpp
)
target_include_directories(ezcore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)

enable_testing()

# Compile .txt.gz dictionaries and LM into memory-mapped binaries
find_package(Python3 REQUIRED COMPONENTS Interpreter)

set(EZDICT_DIR "${CMAKE_CURRENT_BINARY_DIR}/data")
set(EZDICT_MAIN "${EZDICT_DIR}/ez75-main.ezdict")
set(EZDICT_ZHUYIN "${EZDICT_DIR}/ez75-zhuyin.ezdict")
set(EZDICT_LM "${EZDICT_DIR}/ez75-lm.ezlm")
set(EZDICT_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_ezdict.py")
set(EZLM_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_ezlm.py")
set(EZSYNTH_SCRIPT "${CMAKE_CURRENT_SOURCE_DIR}/tools/build_ezsynth.py")

add_custom_command(
    OUTPUT "${EZDICT_MAIN}"
    COMMAND "${Python3_EXECUTABLE}" "${EZSYNTH_SCRIPT}"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ez75-chars.txt.gz"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ez75-lm.txt.gz"
            "${EZDICT_MAIN}"
    DEPENDS "${EZSYNTH_SCRIPT}"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ez75-chars.txt.gz"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ez75-lm.txt.gz"
    COMMENT "Synthesizing unified ez75-main.ezdict"
    VERBATIM
)

add_custom_command(
    OUTPUT "${EZDICT_ZHUYIN}"
    COMMAND "${Python3_EXECUTABLE}" "${EZDICT_SCRIPT}"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ez75-zhuyin.txt.gz"
            "${EZDICT_ZHUYIN}"
    DEPENDS "${EZDICT_SCRIPT}"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ez75-zhuyin.txt.gz"
    COMMENT "Compiling ez75-zhuyin.ezdict"
    VERBATIM
)

add_custom_command(
    OUTPUT "${EZDICT_LM}"
    COMMAND "${Python3_EXECUTABLE}" "${EZLM_SCRIPT}"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ez75-lm.txt.gz"
            "${EZDICT_LM}"
    DEPENDS "${EZLM_SCRIPT}"
            "${CMAKE_CURRENT_SOURCE_DIR}/data/ez75-lm.txt.gz"
    COMMENT "Compiling ez75-lm.ezlm"
    VERBATIM
)

add_custom_target(ezdict_data ALL DEPENDS "${EZDICT_MAIN}" "${EZDICT_ZHUYIN}" "${EZDICT_LM}")

macro(add_ez_test name source)
    add_executable(${name} ${source})
    target_link_libraries(${name} PRIVATE ezcore)
    target_compile_options(${name} PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
    )
endmacro()

add_ez_test(test_learning tests/test_learning.cpp)
add_test(NAME test_learning COMMAND test_learning)

add_ez_test(test_radical tests/test_radical.cpp)
add_test(NAME test_radical COMMAND test_radical)

add_ez_test(test_dict tests/test_dict.cpp)
add_dependencies(test_dict ezdict_data)
add_test(NAME test_dict COMMAND test_dict "${EZDICT_MAIN}" "${EZDICT_ZHUYIN}")

add_ez_test(test_lm tests/test_lm.cpp)
add_dependencies(test_lm ezdict_data)
add_test(NAME test_lm COMMAND test_lm "${EZDICT_LM}")

add_ez_test(test_engine tests/test_engine.cpp)
add_dependencies(test_engine ezdict_data)
add_test(NAME test_engine COMMAND test_engine "${EZDICT_MAIN}" "${EZDICT_ZHUYIN}")

add_ez_test(test_sentence tests/test_sentence.cpp)
add_dependencies(test_sentence ezdict_data)
add_test(NAME test_sentence COMMAND test_sentence "${EZDICT_MAIN}" "${EZDICT_ZHUYIN}" "${EZDICT_LM}")

# Windows TSF COM DLL & verification test
if (WIN32)
    add_subdirectory(tsf)

    add_executable(test_tsf_com tests/test_tsf_com.cpp tsf/guids.cpp)
    target_link_libraries(test_tsf_com PRIVATE eztsf_keys ole32 uuid)
    target_compile_options(test_tsf_com PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
    )
    add_dependencies(test_tsf_com eztsf)
    add_test(NAME test_tsf_com COMMAND test_tsf_com "$<TARGET_FILE:eztsf>")

    add_executable(test_tsf_ui tests/test_tsf_ui.cpp)
    target_link_libraries(test_tsf_ui PRIVATE eztsf_ui)
    target_compile_options(test_tsf_ui PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
    )
    add_dependencies(test_tsf_ui eztsf ez75_icon)
    add_test(NAME test_tsf_ui COMMAND test_tsf_ui
        "$<TARGET_FILE:eztsf>"
        "${CMAKE_CURRENT_BINARY_DIR}/tsf/ez75.ico"
    )

    add_executable(test_settings_sync tests/test_settings_sync.cpp)
    target_link_libraries(test_settings_sync PRIVATE eztsf_storage ezcore)
    target_compile_options(test_settings_sync PRIVATE
        $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>
        $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>
    )
    add_dependencies(test_settings_sync ezsettings)
    add_test(NAME test_settings_sync COMMAND test_settings_sync "$<TARGET_FILE:ezsettings>")
endif()
