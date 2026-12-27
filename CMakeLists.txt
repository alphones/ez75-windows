cmake_minimum_required(VERSION 3.16)
project(ez75windows VERSION 1.0.0 LANGUAGES CXX)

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

# Cross-platform pure C++17 core (zero platform/framework dependencies)
add_library(ezcore STATIC
    core/ezlearning.cpp
    core/ezradical.cpp
)
target_include_directories(ezcore PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/core
)

enable_testing()

add_executable(test_learning tests/test_learning.cpp)
target_link_libraries(test_learning PRIVATE ezcore)
target_compile_options(test_learning PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>)
add_test(NAME test_learning COMMAND test_learning)

add_executable(test_radical tests/test_radical.cpp)
target_link_libraries(test_radical PRIVATE ezcore)
target_compile_options(test_radical PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/UNDEBUG>$<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-UNDEBUG>)
add_test(NAME test_radical COMMAND test_radical)

# Reserved Windows TSF & tools targets (to be implemented per docs/ARCHITECTURE_WINDOWS.md)
if (WIN32)
    # add_subdirectory(tools)  # ezdict_compiler: .txt.gz -> .ezdict
    # add_subdirectory(tsf)    # eztsf.dll (TSF COM Text Service + Direct2D Candidate UI)
    #                          # ezsettings (Settings dialog / WebView2 / WinUI / Win32)
endif()
