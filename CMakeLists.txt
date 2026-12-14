cmake_minimum_required(VERSION 3.28)
project(tg_client LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

option(TG_BUILD_TESTS "Build the unit tests" ON)

if(NOT WIN32)
	message(FATAL_ERROR "This project supports Windows only (prebuilt tdjson DLL from NuGet)")
endif()

include(cmake/download.cmake)

# --- tdjson (TDLib) ---
include(cmake/tdjson.cmake)

# --- Boost (JSON, Program_options) ---
include(cmake/boost.cmake)

# --- stb_image (JPEG of the photo previews) ---
include(cmake/stb.cmake)

# --- flags shared by our targets ---
add_library(tg_options INTERFACE)
target_compile_options(tg_options INTERFACE -Wall -Wextra -Wpedantic)
# static libstdc++/libgcc/winpthread - the .exe files do not depend on compiler DLLs in PATH
target_link_options(tg_options INTERFACE -static)
# std::print writes to the Windows console through libstdc++exp in GCC 14-16
target_link_libraries(tg_options INTERFACE stdc++exp)

# --- logic without tdjson, so the tests run without tdjson.dll ---
add_library(tg_logic STATIC
	src/ChatList.cpp
	src/Commands.cpp
	src/Pages.cpp
	src/Thumbnail.cpp)
target_include_directories(tg_logic PUBLIC src)
target_link_libraries(tg_logic PUBLIC Boost::json PRIVATE stb::image tg_options)

# --- application ---
add_executable(tg_client
	src/main.cpp
	src/App.cpp
	src/Console.cpp
	src/TdClient.cpp)
target_include_directories(tg_client PRIVATE include)
target_link_libraries(tg_client PRIVATE tg_logic tdjson Boost::program_options tg_options)

# tdjson DLLs must be next to the .exe, otherwise the program will not start
add_custom_command(TARGET tg_client POST_BUILD
	COMMAND ${CMAKE_COMMAND} -E copy_if_different ${TDJSON_RUNTIME_DLLS} $<TARGET_FILE_DIR:tg_client>)

# --- tests ---
if(TG_BUILD_TESTS)
	include(cmake/googletest.cmake)
	enable_testing()

	add_executable(tg_tests
		tests/ChatListTest.cpp
		tests/CommandsTest.cpp
		tests/PagesTest.cpp
		tests/ThumbnailTest.cpp)
	target_link_libraries(tg_tests PRIVATE tg_logic tg_options GTest::gtest_main)
	target_compile_definitions(tg_tests PRIVATE TG_FIXTURES_DIR="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")

	include(GoogleTest)
	gtest_discover_tests(tg_tests)
endif()
