# easyMirror desktop application (Windows 10/11 x64)

find_package(Qt6 6.5 REQUIRED COMPONENTS Core Gui Widgets Network)
find_package(PcmFFmpeg REQUIRED)        # cmake/FindPcmFFmpeg.cmake
find_package(Libimobiledevice REQUIRED) # cmake/FindLibimobiledevice.cmake

qt_standard_project_setup()

set(PCM_APP_SOURCES
    main.cpp
    QtMetaTypes.h
    AppController.cpp       AppController.h
    AppSettings.cpp         AppSettings.h
    CrashHandler.cpp        CrashHandler.h
    device/AppleSupport.cpp device/AppleSupport.h
    device/DeviceManager.cpp device/DeviceManager.h
    device/DeviceInfo.h     device/IosHandles.h
    device/ProductNames.cpp device/ProductNames.h
    transport/Transport.h
    transport/UsbmuxTransport.cpp
    transport/TcpTransport.cpp
    stream/StreamSession.cpp stream/StreamSession.h
    decode/VideoDecoder.cpp  decode/VideoDecoder.h
    render/D3D11Renderer.cpp render/D3D11Renderer.h
    render/VideoWidget.cpp   render/VideoWidget.h
    input/InputRouter.cpp    input/InputRouter.h
    control/ControlBackend.h
    control/HidBackendBase.cpp  control/HidBackendBase.h
    control/SerialPort.cpp      control/SerialPort.h
    control/HidBridgeBackend.cpp control/HidBridgeBackend.h
    control/WdaBackend.cpp      control/WdaBackend.h
    mapping/KeyMapStore.cpp  mapping/KeyMapStore.h
    mapping/EmulatorImport.cpp mapping/EmulatorImport.h
    perf/PerfMonitor.cpp     perf/PerfMonitor.h
    perf/SystemTuning.cpp    perf/SystemTuning.h
    perf/UiWatchdog.cpp      perf/UiWatchdog.h
    mapping/OverlayBuilder.cpp mapping/OverlayBuilder.h
    ui/Theme.cpp             ui/Theme.h
    ui/Widgets.cpp           ui/Widgets.h
    ui/Pages.h
    ui/DashboardPage.cpp
    ui/DevicesPage.cpp
    ui/MirrorPage.cpp
    ui/InputPage.cpp
    ui/KeyMappingPage.cpp
    ui/PerformancePage.cpp
    ui/SettingsPage.cpp
    ui/AboutPage.cpp
    ui/ShortcutsPage.cpp
    ui/MainWindow.cpp        ui/MainWindow.h
    resources/easymirror.rc
)

if(PCM_ENABLE_WINRT_BLE)
    list(APPEND PCM_APP_SOURCES
        control/BleHidPeripheral.cpp control/BleHidPeripheral.h
        control/WinBleHidBackend.cpp control/WinBleHidBackend.h)
endif()

qt_add_executable(easyMirror WIN32 ${PCM_APP_SOURCES})

target_include_directories(easyMirror PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
# Logo shared with the iPhone app (rendered from branding/easymirror-icon.svg by tools/render_icons.py).
qt_add_resources(easyMirror "branding" PREFIX "/branding" BASE resources FILES resources/logo.png)
target_compile_definitions(easyMirror PRIVATE
    PCM_VERSION="${PROJECT_VERSION}"
    NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
if(PCM_ENABLE_WINRT_BLE)
    target_compile_definitions(easyMirror PRIVATE PCM_ENABLE_WINRT_BLE)
    # C++/WinRT projection headers ship with the Windows SDK.
    set_source_files_properties(control/BleHidPeripheral.cpp PROPERTIES
        COMPILE_OPTIONS "/bigobj"
        SKIP_AUTOMOC ON)
endif()
pcm_set_warnings(easyMirror)

target_link_libraries(easyMirror PRIVATE
    pcm_core
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network
    PcmFFmpeg::avcodec PcmFFmpeg::avutil
    Libimobiledevice::imobiledevice
    d3d11 dxgi d3dcompiler d2d1 dwrite avrt
    setupapi dbghelp winmm psapi ws2_32)

# Release builds ship easyMirror.pdb next to the exe so the UI watchdog and crash
# reports can name functions (/Z7 keeps Ninja's parallel compiles PDB-free).
if(MSVC)
    target_compile_options(easyMirror PRIVATE $<$<CONFIG:Release>:/Z7>)
    target_link_options(easyMirror PRIVATE $<$<CONFIG:Release>:/DEBUG:FULL /OPT:REF /OPT:ICF>)
endif()
if(PCM_ENABLE_WINRT_BLE)
    target_link_libraries(easyMirror PRIVATE windowsapp)
endif()

# Emulator key-map import tests (need Qt Core, so they live with the app).
if(PCM_BUILD_TESTS)
    add_executable(easymirror_import_tests
        ${PROJECT_SOURCE_DIR}/tests/test_main.cpp
        ${PROJECT_SOURCE_DIR}/tests/test_import.cpp
        mapping/EmulatorImport.cpp mapping/EmulatorImport.h)
    target_include_directories(easymirror_import_tests PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR} ${PROJECT_SOURCE_DIR}/tests)
    target_link_libraries(easymirror_import_tests PRIVATE pcm_core Qt6::Core)
    pcm_set_warnings(easymirror_import_tests)
    add_test(NAME easymirror_import_tests COMMAND easymirror_import_tests)
endif()

set_target_properties(easyMirror PROPERTIES
    OUTPUT_NAME "easyMirror"
    VS_DEBUGGER_ENVIRONMENT "PATH=$<TARGET_FILE_DIR:Qt6::Core>;%PATH%")

# Bundled sample key-map profiles next to the executable.
add_custom_command(TARGET easyMirror POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${PROJECT_SOURCE_DIR}/profiles $<TARGET_FILE_DIR:easyMirror>/profiles)

# ---------------------------------------------------------------------------
# Install / packaging: portable ZIP + NSIS installer (cmake --build . --target package)
# ---------------------------------------------------------------------------
# Layout:  <prefix>/bin/easyMirror.exe (+ DLLs, qt.conf, profiles)   <prefix>/plugins (Qt)
#          <prefix>/docs, README, licenses
set(CMAKE_INSTALL_BINDIR bin)
include(GNUInstallDirs)
install(TARGETS easyMirror RUNTIME DESTINATION bin)
if(MSVC)
    install(FILES $<TARGET_PDB_FILE:easyMirror> DESTINATION bin OPTIONAL)
endif()
install(DIRECTORY ${PROJECT_SOURCE_DIR}/profiles DESTINATION bin)
install(FILES
    ${PROJECT_SOURCE_DIR}/README.md
    ${PROJECT_SOURCE_DIR}/LICENSE
    ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
    DESTINATION .)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/docs DESTINATION .)

# Qt plugins/DLLs (windeployqt under the hood)
qt_generate_deploy_app_script(TARGET easyMirror OUTPUT_SCRIPT PCM_DEPLOY_SCRIPT NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT ${PCM_DEPLOY_SCRIPT})
# Third-party DLLs (FFmpeg, libimobiledevice, libplist, libusbmuxd, OpenSSL, spdlog)
set(PCM_RUNTIME_DLL_DIRS ${PCM_FFMPEG_BIN_DIR})
if(DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
    list(APPEND PCM_RUNTIME_DLL_DIRS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin")
endif()
install(CODE "set(PCM_RUNTIME_DLL_DIRS \"${PCM_RUNTIME_DLL_DIRS}\")")
install(CODE [[
    file(GET_RUNTIME_DEPENDENCIES
        EXECUTABLES "${CMAKE_INSTALL_PREFIX}/bin/easyMirror.exe"
        RESOLVED_DEPENDENCIES_VAR deps
        UNRESOLVED_DEPENDENCIES_VAR missing
        DIRECTORIES ${PCM_RUNTIME_DLL_DIRS}
        PRE_EXCLUDE_REGEXES "api-ms-.*" "ext-ms-.*" "[Qq]t6.*"
        POST_EXCLUDE_REGEXES ".*[Ss]ystem32/.*\\.dll" ".*[Ss]ys[Ww][Oo][Ww]64/.*\\.dll")
    foreach(d IN LISTS deps)
        file(INSTALL "${d}" DESTINATION "${CMAKE_INSTALL_PREFIX}/bin")
    endforeach()
    if(missing)
        message(STATUS "Unresolved (system) DLLs: ${missing}")
    endif()
]])

# MSVC C++ runtime (vcruntime140*.dll, msvcp140*.dll) next to the exe, so the
# portable ZIP runs on a clean Windows without the VC++ Redistributable.
# The UCRT is part of Windows 10/11.
if(MSVC)
    set(CMAKE_INSTALL_SYSTEM_RUNTIME_DESTINATION bin)
    set(CMAKE_INSTALL_UCRT_LIBRARIES OFF)
    include(InstallRequiredSystemLibraries)
endif()

set(CPACK_PACKAGE_NAME "easyMirror")
set(CPACK_PACKAGE_VENDOR "easyMirror")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "iPhone trên màn hình PC")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_INSTALL_DIRECTORY "easyMirror")
set(CPACK_PACKAGE_EXECUTABLES "easyMirror" "easyMirror")
set(CPACK_RESOURCE_FILE_LICENSE ${PROJECT_SOURCE_DIR}/LICENSE)
set(CPACK_GENERATOR "ZIP;NSIS")
set(CPACK_PACKAGE_FILE_NAME "easyMirror-${PROJECT_VERSION}-win64")
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
set(CPACK_NSIS_MUI_ICON ${CMAKE_CURRENT_SOURCE_DIR}/resources/easymirror.ico)
set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\easyMirror.exe")
set(CPACK_NSIS_DISPLAY_NAME "easyMirror")
set(CPACK_NSIS_CREATE_ICONS_EXTRA "CreateShortCut '$DESKTOP\\\\easyMirror.lnk' '$INSTDIR\\\\bin\\\\easyMirror.exe'")
set(CPACK_NSIS_DELETE_ICONS_EXTRA "Delete '$DESKTOP\\\\easyMirror.lnk'")
include(CPack)
