# Touching You for SkyrimNet: an SKSE plugin that tells SkyrimNet what the mod does.
#
# Linux: the game-free core and its tests.    Windows (MSVC, vcpkg): the DLL as well.
cmake_minimum_required(VERSION 3.24)
project(TouchingYouSkyrimNet VERSION 0.2.1 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

add_library(bridge_core STATIC
  core/IniFile.cpp core/IniSettings.cpp core/LogTail.cpp core/Text.cpp core/TouchLog.cpp core/TouchStory.cpp)
target_include_directories(bridge_core PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
if(MSVC)
  target_compile_options(bridge_core PRIVATE /W4 /WX /permissive- /utf-8)
else()
  target_compile_options(bridge_core PRIVATE -Wall -Wextra -Wpedantic -Werror)
endif()

enable_testing()
add_executable(bridge_tests tests/CoreTests.cpp)
target_link_libraries(bridge_tests PRIVATE bridge_core)
target_compile_definitions(bridge_tests PRIVATE BRIDGE_FIXTURES="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures")
if(MSVC)
  target_compile_options(bridge_tests PRIVATE /W4 /permissive- /utf-8 /D_CRT_SECURE_NO_WARNINGS)
endif()
add_test(NAME bridge_core COMMAND bridge_tests)

if(WIN32)
  find_package(CommonLibSSE CONFIG REQUIRED)
  add_commonlibsse_plugin(TouchingYouSkyrimNet
    NAME TouchingYouSkyrimNet
    AUTHOR "Pt0l3my"
    VERSION ${PROJECT_VERSION}
    SOURCES plugin/TouchingYou.cpp plugin/Game.cpp plugin/OwnSettings.cpp plugin/Papyrus.cpp plugin/SkyrimNet.cpp)
  target_compile_definitions(TouchingYouSkyrimNet PRIVATE BRIDGE_VERSION="${PROJECT_VERSION}" _UNICODE UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
  target_compile_options(TouchingYouSkyrimNet PRIVATE /W4 /permissive- /utf-8 /Zc:preprocessor /EHsc)
  target_precompile_headers(TouchingYouSkyrimNet PRIVATE plugin/PCH.h)
  target_include_directories(TouchingYouSkyrimNet PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}")
  target_link_libraries(TouchingYouSkyrimNet PRIVATE bridge_core)
endif()
