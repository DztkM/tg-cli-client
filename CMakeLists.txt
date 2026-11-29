cmake_minimum_required(VERSION 3.28)
project(tg_client LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# no C++20 modules in this project, skip the dependency scanning step
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

if(NOT WIN32)
    message(FATAL_ERROR "This project supports Windows only (prebuilt tdjson DLL from NuGet)")
endif()

include(cmake/download.cmake)

# --- tdjson (TDLib) ---
include(cmake/tdjson.cmake)

# --- Boost (JSON, Program_options) ---
include(cmake/boost.cmake)

# --- application ---
add_executable(tg_client src/main.cpp)
target_include_directories(tg_client PRIVATE include)
target_link_libraries(tg_client PRIVATE tdjson Boost::json Boost::program_options)
target_compile_options(tg_client PRIVATE -Wall -Wextra -Wpedantic)

# static libstdc++/libgcc/winpthread - the .exe does not depend on compiler DLLs in PATH
target_link_options(tg_client PRIVATE -static)

# tdjson DLLs must be next to the .exe, otherwise the program will not start
add_custom_command(TARGET tg_client POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TDJSON_RUNTIME_DLLS} $<TARGET_FILE_DIR:tg_client>)
