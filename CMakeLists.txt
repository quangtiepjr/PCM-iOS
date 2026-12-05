cmake_minimum_required(VERSION 3.21)

project(easyMirror
    VERSION 0.11.0
    DESCRIPTION "iPhone trên màn hình PC - iPhone screen mirroring & desktop control over USB"
    HOMEPAGE_URL "https://github.com/quangtiepjr/PCM-iOS"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")

# The desktop application needs Windows 10/11, Qt 6, FFmpeg and libimobiledevice.
# The platform-independent core (protocols, key mapping, pointer maths) and its
# unit tests build anywhere, so CI can verify them on Linux too.
if(WIN32)
    set(_pcm_app_default ON)
else()
    set(_pcm_app_default OFF)
endif()
option(PCM_BUILD_APP "Build the easyMirror Windows desktop application" ${_pcm_app_default})
option(PCM_BUILD_TESTS "Build unit tests for the portable core" ON)
option(PCM_ENABLE_WINRT_BLE "Build the experimental Windows Bluetooth LE HID backend (C++/WinRT)" ON)
option(PCM_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

include(CompilerWarnings)

# ---------------------------------------------------------------------------
# pcm_core: portable, dependency-free
# ---------------------------------------------------------------------------
add_library(pcm_core STATIC
    src/core/AnnexB.cpp
    src/core/HidBridgeProtocol.cpp
    src/core/HidUsage.cpp
    src/core/Log.cpp
    src/core/MappingEngine.cpp
    src/core/PcmProtocol.cpp
    src/core/PointerTracker.cpp
)
target_include_directories(pcm_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
pcm_set_warnings(pcm_core)
find_package(Threads REQUIRED)
target_link_libraries(pcm_core PUBLIC Threads::Threads)

if(PCM_BUILD_APP)
    find_package(spdlog CONFIG QUIET)
    if(spdlog_FOUND)
        target_compile_definitions(pcm_core PUBLIC PCM_USE_SPDLOG)
        target_link_libraries(pcm_core PUBLIC spdlog::spdlog)
    else()
        message(WARNING "spdlog not found - using the built-in log sink")
    endif()
endif()

if(PCM_BUILD_TESTS)
    enable_testing()
    add_executable(pcm_core_tests
        tests/test_main.cpp
        tests/test_protocol.cpp
        tests/test_control.cpp
        tests/test_firmware_compat.cpp
    )
    target_link_libraries(pcm_core_tests PRIVATE pcm_core)
    target_include_directories(pcm_core_tests PRIVATE tests)
    pcm_set_warnings(pcm_core_tests)
    add_test(NAME pcm_core_tests COMMAND pcm_core_tests)
endif()

# Protocol probe (CLI, portable): talks to tools/fake_device.py or a companion via iproxy.
add_executable(pcm_probe tools/pcm_probe.cpp src/app/transport/TcpTransport.cpp)
target_include_directories(pcm_probe PRIVATE src/app)
target_link_libraries(pcm_probe PRIVATE pcm_core)
if(WIN32)
    target_link_libraries(pcm_probe PRIVATE ws2_32)
endif()

if(PCM_BUILD_APP)
    add_subdirectory(src/app)
endif()
