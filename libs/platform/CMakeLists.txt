set(SNAPCOVE_PLATFORM_SOURCES
    src/SnapCoveProcessDpi.cpp
    src/SnapCoveScreenTopology.cpp
    src/SnapCoveCoordinateMapper.cpp
    src/SnapCoveCaptureCoordinator.cpp
    src/SnapCovePlatformCaptureService.cpp
    src/SnapCoveGlobalHotkeyManager.cpp
    src/SnapCoveGlobalMouseHook.cpp
    src/SnapCoveInputEventHook.cpp
    src/SnapCoveAudioCapture.cpp
    src/SnapCoveCameraCapture.cpp
    src/SnapCovePlatformService.cpp
    src/SnapCoveWindowLevel.cpp
    src/SnapCoveWindowCapture.cpp
    src/SnapCoveWindowDetector.cpp
    src/SnapCoveUiAutomationDetector.cpp
    src/SnapCoveAutostartService.cpp)

if(APPLE)
    list(APPEND SNAPCOVE_PLATFORM_SOURCES
        src/SnapCoveMacSupport.mm
        src/SnapCoveMacMedia.mm
        src/SnapCoveMacCaptureBackend.mm
        src/SnapCoveMacInput.mm)
    set_source_files_properties(
        src/SnapCoveMacSupport.mm
        src/SnapCoveMacMedia.mm
        src/SnapCoveMacCaptureBackend.mm
        src/SnapCoveMacInput.mm
        PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
elseif(UNIX)
    list(APPEND SNAPCOVE_PLATFORM_SOURCES
        src/SnapCoveX11Support.cpp
        src/SnapCoveX11CaptureBackend.cpp
        src/SnapCoveWaylandCaptureBackend.cpp
        src/SnapCoveGnomeShortcutSync.cpp
        src/SnapCoveLinuxCursorEnvironment.cpp)
else()
    list(APPEND SNAPCOVE_PLATFORM_SOURCES
        src/SnapCoveGdiCaptureBackend.cpp
        src/SnapCoveWgcCaptureBackend.cpp)
endif()

add_library(snapcove_platform STATIC ${SNAPCOVE_PLATFORM_SOURCES})

target_include_directories(snapcove_platform
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src)

target_link_libraries(snapcove_platform
    PUBLIC
        snapcove_api
        snapcove_core
        Qt6::Core
        Qt6::Gui)

if(UNIX AND NOT APPLE)
    find_package(X11 REQUIRED)
    target_link_libraries(snapcove_platform
        PUBLIC
            X11::X11)
    target_link_libraries(snapcove_platform PRIVATE
        X11::Xext
        X11::Xfixes
        X11::Xi
        X11::Xrandr
        X11::Xcomposite
        X11::Xtst
        ${CMAKE_DL_LIBS})
    find_package(Qt6 REQUIRED COMPONENTS Multimedia)
    target_link_libraries(snapcove_platform PRIVATE Qt6::Multimedia)
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_link_libraries(snapcove_platform PRIVATE Qt6::DBus)
    target_compile_definitions(snapcove_platform PRIVATE SNAPCOVE_X11=1)

    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SNAPCOVE_PIPEWIRE QUIET IMPORTED_TARGET libpipewire-0.3)
    if(SNAPCOVE_PIPEWIRE_FOUND)
        target_link_libraries(snapcove_platform PRIVATE PkgConfig::SNAPCOVE_PIPEWIRE)
        target_compile_definitions(snapcove_platform PRIVATE SNAPCOVE_HAVE_PIPEWIRE=1)
    else()
        message(STATUS "SnapCove: 未找到 libpipewire-0.3，Wayland 门户 ScreenCast 采集不可用")
    endif()
    pkg_check_modules(SNAPCOVE_PULSE REQUIRED IMPORTED_TARGET libpulse-simple libpulse)
    target_link_libraries(snapcove_platform PRIVATE PkgConfig::SNAPCOVE_PULSE)

    pkg_check_modules(SNAPCOVE_ATSPI QUIET IMPORTED_TARGET atspi-2)
    if(SNAPCOVE_ATSPI_FOUND)
        pkg_check_modules(SNAPCOVE_GLIB QUIET IMPORTED_TARGET glib-2.0 gobject-2.0)
        target_link_libraries(snapcove_platform PRIVATE PkgConfig::SNAPCOVE_ATSPI)
        if(SNAPCOVE_GLIB_FOUND)
            target_link_libraries(snapcove_platform PRIVATE PkgConfig::SNAPCOVE_GLIB)
        endif()
        target_compile_definitions(snapcove_platform PRIVATE SNAPCOVE_HAVE_ATSPI=1)
    endif()
endif()

if(WIN32)
    target_link_libraries(snapcove_platform PRIVATE
        d3d11
        dxgi
        shcore
        dwmapi
        windowsapp
        ole32
        oleaut32
        uiautomationcore
        runtimeobject
        user32
        mfplat
        mfreadwrite
        mfuuid
        Mf)
endif()

if(APPLE)
    find_library(SNAPCOVE_COCOA_FRAMEWORK Cocoa REQUIRED)
    find_library(SNAPCOVE_APPKIT_FRAMEWORK AppKit REQUIRED)
    find_library(SNAPCOVE_FOUNDATION_FRAMEWORK Foundation REQUIRED)
    find_library(SNAPCOVE_COREGRAPHICS_FRAMEWORK CoreGraphics REQUIRED)
    find_library(SNAPCOVE_COREFOUNDATION_FRAMEWORK CoreFoundation REQUIRED)
    find_library(SNAPCOVE_APPLICATIONSERVICES_FRAMEWORK ApplicationServices REQUIRED)
    find_library(SNAPCOVE_COREVIDEO_FRAMEWORK CoreVideo REQUIRED)
    find_library(SNAPCOVE_COREMEDIA_FRAMEWORK CoreMedia REQUIRED)
    find_library(SNAPCOVE_COREAUDIO_FRAMEWORK CoreAudio REQUIRED)
    find_library(SNAPCOVE_AVFOUNDATION_FRAMEWORK AVFoundation REQUIRED)
    find_library(SNAPCOVE_SCREENCAPTUREKIT_FRAMEWORK ScreenCaptureKit)
    find_library(SNAPCOVE_COREIMAGE_FRAMEWORK CoreImage REQUIRED)
    find_library(SNAPCOVE_CARBON_FRAMEWORK Carbon REQUIRED)

    target_link_libraries(snapcove_platform PRIVATE
        ${SNAPCOVE_COCOA_FRAMEWORK}
        ${SNAPCOVE_APPKIT_FRAMEWORK}
        ${SNAPCOVE_FOUNDATION_FRAMEWORK}
        ${SNAPCOVE_COREGRAPHICS_FRAMEWORK}
        ${SNAPCOVE_COREFOUNDATION_FRAMEWORK}
        ${SNAPCOVE_APPLICATIONSERVICES_FRAMEWORK}
        ${SNAPCOVE_COREVIDEO_FRAMEWORK}
        ${SNAPCOVE_COREMEDIA_FRAMEWORK}
        ${SNAPCOVE_COREAUDIO_FRAMEWORK}
        ${SNAPCOVE_AVFOUNDATION_FRAMEWORK}
        ${SNAPCOVE_COREIMAGE_FRAMEWORK}
        ${SNAPCOVE_CARBON_FRAMEWORK})

    if(SNAPCOVE_SCREENCAPTUREKIT_FRAMEWORK)
        target_link_libraries(snapcove_platform PRIVATE ${SNAPCOVE_SCREENCAPTUREKIT_FRAMEWORK})
        target_compile_definitions(snapcove_platform PRIVATE SNAPCOVE_HAVE_SCREENCAPTUREKIT=1)
    endif()
endif()

snapCoveConfigureTarget(snapcove_platform)
