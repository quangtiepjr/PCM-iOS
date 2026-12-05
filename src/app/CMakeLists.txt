# PCM-iOS desktop application (Windows 10/11 x64)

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
    ui/MainWindow.cpp        ui/MainWindow.h
    resources/pcm-ios.rc
)

if(PCM_ENABLE_WINRT_BLE)
    list(APPEND PCM_APP_SOURCES
        control/BleHidPeripheral.cpp control/BleHidPeripheral.h
        control/WinBleHidBackend.cpp control/WinBleHidBackend.h)
endif()

qt_add_executable(PCM-iOS WIN32 ${PCM_APP_SOURCES})

target_include_directories(PCM-iOS PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_compile_definitions(PCM-iOS PRIVATE
    PCM_VERSION="${PROJECT_VERSION}"
    NOMINMAX WIN32_LEAN_AND_MEAN UNICODE _UNICODE)
if(PCM_ENABLE_WINRT_BLE)
    target_compile_definitions(PCM-iOS PRIVATE PCM_ENABLE_WINRT_BLE)
    # C++/WinRT projection headers ship with the Windows SDK.
    set_source_files_properties(control/BleHidPeripheral.cpp PROPERTIES
        COMPILE_OPTIONS "/bigobj"
        SKIP_AUTOMOC ON)
endif()
pcm_set_warnings(PCM-iOS)

target_link_libraries(PCM-iOS PRIVATE
    pcm_core
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Network
    PcmFFmpeg::avcodec PcmFFmpeg::avutil
    Libimobiledevice::imobiledevice
    d3d11 dxgi d3dcompiler d2d1 dwrite avrt
    setupapi dbghelp winmm psapi ws2_32)

# Release builds ship PCM-iOS.pdb next to the exe so the UI watchdog and crash
# reports can name functions (/Z7 keeps Ninja's parallel compiles PDB-free).
if(MSVC)
    target_compile_options(PCM-iOS PRIVATE $<$<CONFIG:Release>:/Z7>)
    target_link_options(PCM-iOS PRIVATE $<$<CONFIG:Release>:/DEBUG:FULL /OPT:REF /OPT:ICF>)
endif()
if(PCM_ENABLE_WINRT_BLE)
    target_link_libraries(PCM-iOS PRIVATE windowsapp)
endif()

set_target_properties(PCM-iOS PROPERTIES
    OUTPUT_NAME "PCM-iOS"
    VS_DEBUGGER_ENVIRONMENT "PATH=$<TARGET_FILE_DIR:Qt6::Core>;%PATH%")

# Bundled sample key-map profiles next to the executable.
add_custom_command(TARGET PCM-iOS POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${PROJECT_SOURCE_DIR}/profiles $<TARGET_FILE_DIR:PCM-iOS>/profiles)

# ---------------------------------------------------------------------------
# Install / packaging: portable ZIP + NSIS installer (cmake --build . --target package)
# ---------------------------------------------------------------------------
# Layout:  <prefix>/bin/PCM-iOS.exe (+ DLLs, qt.conf, profiles)   <prefix>/plugins (Qt)
#          <prefix>/docs, README, licenses
set(CMAKE_INSTALL_BINDIR bin)
include(GNUInstallDirs)
install(TARGETS PCM-iOS RUNTIME DESTINATION bin)
if(MSVC)
    install(FILES $<TARGET_PDB_FILE:PCM-iOS> DESTINATION bin OPTIONAL)
endif()
install(DIRECTORY ${PROJECT_SOURCE_DIR}/profiles DESTINATION bin)
install(FILES
    ${PROJECT_SOURCE_DIR}/README.md
    ${PROJECT_SOURCE_DIR}/LICENSE
    ${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md
    DESTINATION .)
install(DIRECTORY ${PROJECT_SOURCE_DIR}/docs DESTINATION .)

# Qt plugins/DLLs (windeployqt under the hood)
qt_generate_deploy_app_script(TARGET PCM-iOS OUTPUT_SCRIPT PCM_DEPLOY_SCRIPT NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT ${PCM_DEPLOY_SCRIPT})
# Third-party DLLs (FFmpeg, libimobiledevice, libplist, libusbmuxd, OpenSSL, spdlog)
set(PCM_RUNTIME_DLL_DIRS ${PCM_FFMPEG_BIN_DIR})
if(DEFINED VCPKG_INSTALLED_DIR AND DEFINED VCPKG_TARGET_TRIPLET)
    list(APPEND PCM_RUNTIME_DLL_DIRS "${VCPKG_INSTALLED_DIR}/${VCPKG_TARGET_TRIPLET}/bin")
endif()
install(CODE "set(PCM_RUNTIME_DLL_DIRS \"${PCM_RUNTIME_DLL_DIRS}\")")
install(CODE [[
    file(GET_RUNTIME_DEPENDENCIES
        EXECUTABLES "${CMAKE_INSTALL_PREFIX}/bin/PCM-iOS.exe"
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

set(CPACK_PACKAGE_NAME "PCM-iOS")
set(CPACK_PACKAGE_VENDOR "PCM-iOS")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "PC Mirroring for iOS")
set(CPACK_PACKAGE_VERSION ${PROJECT_VERSION})
set(CPACK_PACKAGE_INSTALL_DIRECTORY "PCM-iOS")
set(CPACK_PACKAGE_EXECUTABLES "PCM-iOS" "PCM-iOS")
set(CPACK_RESOURCE_FILE_LICENSE ${PROJECT_SOURCE_DIR}/LICENSE)
set(CPACK_GENERATOR "ZIP;NSIS")
set(CPACK_PACKAGE_FILE_NAME "PCM-iOS-${PROJECT_VERSION}-win64")
set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
set(CPACK_NSIS_MUI_ICON ${CMAKE_CURRENT_SOURCE_DIR}/resources/pcm-ios.ico)
set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\PCM-iOS.exe")
set(CPACK_NSIS_DISPLAY_NAME "PCM-iOS")
set(CPACK_NSIS_CREATE_ICONS_EXTRA "CreateShortCut '$DESKTOP\\\\PCM-iOS.lnk' '$INSTDIR\\\\bin\\\\PCM-iOS.exe'")
set(CPACK_NSIS_DELETE_ICONS_EXTRA "Delete '$DESKTOP\\\\PCM-iOS.lnk'")
include(CPack)
