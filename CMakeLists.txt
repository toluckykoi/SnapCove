cmake_minimum_required(VERSION 3.21)

project(SnapCove VERSION 1.0.10 LANGUAGES CXX)

if(UNIX AND NOT APPLE AND CMAKE_INSTALL_PREFIX_INITIALIZED_TO_DEFAULT)
    set(CMAKE_INSTALL_PREFIX "/opt/snapcove" CACHE PATH
        "SnapCove Linux 安装前缀" FORCE)
endif()

if(MSVC AND (MSVC_VERSION LESS 1930 OR MSVC_VERSION GREATER_EQUAL 1950))
    message(FATAL_ERROR
        "SnapCove with Qt 6.5.3 requires MSVC v143 (VS2022). "
        "VS2026 removes stdext and cannot compile Qt 6.5.3. "
        "Current MSVC_VERSION=${MSVC_VERSION}")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(APPLE)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(CMAKE_OBJCXX_EXTENSIONS OFF)
    enable_language(OBJCXX)
endif()

if(MSVC)
    set(CMAKE_EXE_LINKER_FLAGS_RELEASE "${CMAKE_EXE_LINKER_FLAGS_RELEASE} /DEBUG /OPT:REF /OPT:ICF")
endif()

set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTOUIC ON)
set(CMAKE_AUTORCC ON)

option(SNAPCOVE_BUILD_TESTS "Build SnapCove tests and test tools" OFF)
option(SNAPCOVE_WARNINGS_AS_ERRORS "Treat warnings as errors for first-party targets" OFF)
set(SNAPCOVE_WITH_OCR ON)
option(SNAPCOVE_REQUIRE_GPU
    "Fail configure when Vulkan/Metal GPU shaders cannot be compiled (CI must never fall back to CPU-only)" OFF)

find_package(Qt6 6.5.3 REQUIRED COMPONENTS Core Gui Widgets Network Sql PrintSupport Concurrent Qml)
if(SNAPCOVE_BUILD_TESTS)
    find_package(Qt6 6.5.3 REQUIRED COMPONENTS Test)
endif()

# macOS 26 SDK 已移除 AGL.framework，但 Qt6::Gui 等目标的
# INTERFACE_LINK_LIBRARIES 仍带有 -framework AGL，导致链接失败。
# 仅在 SDK 确实没有 AGL.framework 时剔除该依赖。
function(_snapCoveStripAglFramework _snapCoveTarget)
    if(NOT TARGET "${_snapCoveTarget}")
        return()
    endif()
    # 别名目标不能直接设置属性，解析到真实目标
    get_target_property(_snapCoveAliased "${_snapCoveTarget}" ALIASED_TARGET)
    set(_snapCoveRealTarget "${_snapCoveTarget}")
    if(_snapCoveAliased)
        set(_snapCoveRealTarget "${_snapCoveAliased}")
    endif()
    get_target_property(_snapCoveLibs "${_snapCoveRealTarget}"
        INTERFACE_LINK_LIBRARIES)
    if(NOT _snapCoveLibs)
        return()
    endif()
    set(_snapCoveLibsFiltered)
    set(_snapCoveLibsChanged FALSE)
    foreach(_snapCoveLib IN LISTS _snapCoveLibs)
        if(_snapCoveLib STREQUAL "-framework AGL"
                OR _snapCoveLib MATCHES "/AGL\\.framework$")
            set(_snapCoveLibsChanged TRUE)
            continue()
        endif()
        list(APPEND _snapCoveLibsFiltered "${_snapCoveLib}")
    endforeach()
    if(_snapCoveLibsChanged)
        set_target_properties("${_snapCoveRealTarget}" PROPERTIES
            INTERFACE_LINK_LIBRARIES "${_snapCoveLibsFiltered}")
    endif()
endfunction()

if(APPLE)
    set(_snapCoveSdkRoot "${CMAKE_OSX_SYSROOT}")
    if(NOT _snapCoveSdkRoot)
        execute_process(
            COMMAND xcrun --sdk macosx --show-sdk-path
            OUTPUT_VARIABLE _snapCoveSdkRoot
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
            RESULT_VARIABLE _snapCoveXcrunResult)
        if(NOT _snapCoveXcrunResult STREQUAL "0")
            set(_snapCoveSdkRoot "")
        endif()
    elseif(NOT IS_DIRECTORY "${_snapCoveSdkRoot}")
        # CMAKE_OSX_SYSROOT 可能是 SDK 名称（如 macosx），按名称解析实际路径
        execute_process(
            COMMAND xcrun --sdk "${_snapCoveSdkRoot}" --show-sdk-path
            OUTPUT_VARIABLE _snapCoveSdkRoot
            OUTPUT_STRIP_TRAILING_WHITESPACE
            ERROR_QUIET
            RESULT_VARIABLE _snapCoveXcrunResult)
        if(NOT _snapCoveXcrunResult STREQUAL "0")
            set(_snapCoveSdkRoot "")
        endif()
    endif()
    set(_snapCoveAglFramework
        "${_snapCoveSdkRoot}/System/Library/Frameworks/AGL.framework")
    if(_snapCoveSdkRoot AND NOT EXISTS "${_snapCoveAglFramework}")
        foreach(_snapCoveAglTarget
                WrapOpenGL::WrapOpenGL
                Qt6::Gui
                Qt6::OpenGL
                Qt6::OpenGLWidgets)
            _snapCoveStripAglFramework("${_snapCoveAglTarget}")
        endforeach()
    endif()
endif()

qt_standard_project_setup()

if(WIN32)
    set(SNAPCOVE_DEPS_PLATFORM "windows")
elseif(APPLE)
    set(SNAPCOVE_DEPS_PLATFORM "macos")
else()
    set(SNAPCOVE_DEPS_PLATFORM "linux")
endif()
set(SNAPCOVE_THIRD_PARTY_DIR
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/${SNAPCOVE_DEPS_PLATFORM}"
    CACHE PATH "当前平台的第三方依赖根目录")

include(cmake/SnapCoveHelpers.cmake)

if(SNAPCOVE_WITH_OCR)
    set(SNAPCOVE_OCR_MODEL_DIR
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/ocr-models/rapidocr"
        CACHE PATH "RapidOCR PP-OCRv6 模型目录")
    set(_snapCoveOcrRequiredModels
        "PP-OCRv6_det_medium.onnx"
        "PP-OCRv6_rec_medium.onnx"
        "ppocrv6_dict.txt"
        "ch_PP-LCNet_x1_0_textline_ori_cls_server.onnx")
    foreach(_snapCoveOcrModel IN LISTS _snapCoveOcrRequiredModels)
        if(NOT EXISTS "${SNAPCOVE_OCR_MODEL_DIR}/${_snapCoveOcrModel}")
            message(FATAL_ERROR
                "SnapCove: 缺少 OCR 模型 ${SNAPCOVE_OCR_MODEL_DIR}/${_snapCoveOcrModel}。"
                "请运行 scripts/download-ocr-models.ps1（Windows）或 "
                "scripts/download-ocr-models.sh（macOS/Linux）下载 PP-OCRv6 medium 模型；"
                "本项目不会降级使用低精度模型。")
        endif()
    endforeach()

    set(SNAPCOVE_OCR_DIRECTML OFF)
    if(WIN32)
        if(CMAKE_SYSTEM_PROCESSOR MATCHES "^(ARM64|arm64|aarch64)$")
            set(SNAPCOVE_OCR_ORT_RUNTIME_DIR "win-arm64")
        else()
            set(SNAPCOVE_OCR_ORT_RUNTIME_DIR "win-x64")
        endif()
        set(SNAPCOVE_OCR_ORT_PACKAGE_DIR
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/windows/onnxruntime-directml/1.24.4/pkg"
            CACHE PATH "ONNX Runtime DirectML NuGet 包解压目录")
        if(EXISTS "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/build/native/include/onnxruntime_cxx_api.h"
                AND EXISTS "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/runtimes/${SNAPCOVE_OCR_ORT_RUNTIME_DIR}/native/onnxruntime.lib")
            set(SNAPCOVE_OCR_DIRECTML ON)
        else()
            message(WARNING
                "SnapCove: 未找到 ONNX Runtime DirectML 包 "
                "(${SNAPCOVE_OCR_ORT_PACKAGE_DIR})，Windows 将回退到 RapidOCR Vulkan/CPU。")
        endif()
    endif()

    set(PPOCR_SILENT_WARNINGS ON)
    set(PPOCR_BUILD_SHARED OFF CACHE BOOL "" FORCE)
    set(PPOCR_BUILD_STATIC ON CACHE BOOL "" FORCE)
    set(PPOCR_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(PPOCR_BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(PPOCR_ENABLE_VULKAN ON CACHE BOOL "" FORCE)
    if(APPLE)
        set(PPOCR_ENABLE_METAL ON CACHE BOOL "" FORCE)
    else()
        set(PPOCR_ENABLE_METAL OFF CACHE BOOL "" FORCE)
    endif()
    if(WIN32)
        set(_snapCoveOcrGlslang
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/windows/rapidocr-glslang/bin/glslang.exe")
        if(EXISTS "${_snapCoveOcrGlslang}")
            set(PPOCR_GLSLANG_EXECUTABLE "${_snapCoveOcrGlslang}"
                CACHE FILEPATH "Windows glslang compiler for RapidOCR Vulkan shaders" FORCE)
        endif()
    else()
        unset(PPOCR_GLSLANG_EXECUTABLE CACHE)
    endif()
    add_subdirectory(third_party/rapidocrlite
        "${CMAKE_BINARY_DIR}/third_party/rapidocrlite")

    if(SNAPCOVE_REQUIRE_GPU)
        if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/rapidocrlite/third_party/Vulkan-Headers/include/vulkan/vulkan.h")
            message(FATAL_ERROR
                "SnapCove: SNAPCOVE_REQUIRE_GPU=ON，但缺少 RapidOCR 的 Vulkan-Headers，"
                "拒绝退化为 CPU-only 构建。")
        endif()
        if(WIN32)
            if(NOT EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/windows/rapidocr-glslang/bin/glslang.exe")
                message(FATAL_ERROR
                    "SnapCove: SNAPCOVE_REQUIRE_GPU=ON，但缺少 third_party/windows/rapidocr-glslang/bin/glslang.exe。")
            endif()
        else()
            find_program(_snapCoveRequireGlslang NAMES glslangValidator glslang)
            if(NOT _snapCoveRequireGlslang)
                message(FATAL_ERROR
                    "SnapCove: SNAPCOVE_REQUIRE_GPU=ON，但找不到 glslangValidator/glslang（Vulkan 着色器编译必需）。")
            endif()
        endif()
        if(APPLE)
            find_program(_snapCoveRequireSpirvCross NAMES spirv-cross)
            if(NOT _snapCoveRequireSpirvCross)
                message(FATAL_ERROR
                    "SnapCove: SNAPCOVE_REQUIRE_GPU=ON，但找不到 spirv-cross（Metal 着色器编译必需）。")
            endif()
        endif()
    endif()
endif()

option(SNAPCOVE_WITH_OPENCV "长截图位移检测使用 OpenCV（平台内置包）" ON)
set(SNAPCOVE_OPENCV_FOUND FALSE)
set(SNAPCOVE_OPENCV_RUNTIME_DLLS "")
set(SNAPCOVE_OPENCV_LIB_DIR "")
if(SNAPCOVE_WITH_OPENCV)
    set(_snapCoveOpenCVConfigDirs
        "${SNAPCOVE_THIRD_PARTY_DIR}/opencv/lib/cmake/opencv4"
        "${SNAPCOVE_THIRD_PARTY_DIR}/opencv/build")
    set(_snapCoveOpenCVConfigDir "")
    foreach(_snapCoveCandidate IN LISTS _snapCoveOpenCVConfigDirs)
        if(EXISTS "${_snapCoveCandidate}/OpenCVConfig.cmake")
            set(_snapCoveOpenCVConfigDir "${_snapCoveCandidate}")
            break()
        endif()
    endforeach()
    if(_snapCoveOpenCVConfigDir)
        set(OpenCV_DIR "${_snapCoveOpenCVConfigDir}" CACHE PATH
            "SnapCove bundled OpenCV" FORCE)
        find_package(OpenCV QUIET COMPONENTS core imgproc
            PATHS "${_snapCoveOpenCVConfigDir}" NO_DEFAULT_PATH)
    endif()
    if(OpenCV_FOUND)
        set(SNAPCOVE_OPENCV_FOUND TRUE)
        file(GLOB SNAPCOVE_OPENCV_RUNTIME_DLLS
            "${OpenCV_DIR}/x64/*/bin/opencv_world*.dll"
            "${OpenCV_DIR}/../../../bin/opencv_world*.dll")
        list(LENGTH SNAPCOVE_OPENCV_RUNTIME_DLLS _snapCoveOpencvDllCount)
        if(_snapCoveOpencvDllCount GREATER 0)
            list(GET SNAPCOVE_OPENCV_RUNTIME_DLLS 0 _snapCoveOpencvFirstDll)
            get_filename_component(SNAPCOVE_OPENCV_BIN_DIR
                "${_snapCoveOpencvFirstDll}" DIRECTORY)
        endif()
        if(UNIX AND NOT APPLE)
            foreach(_snapCoveOpencvLib IN LISTS OpenCV_LIBS)
                if(IS_ABSOLUTE "${_snapCoveOpencvLib}")
                    get_filename_component(SNAPCOVE_OPENCV_LIB_DIR
                        "${_snapCoveOpencvLib}" DIRECTORY)
                    break()
                endif()
            endforeach()
            if(NOT SNAPCOVE_OPENCV_LIB_DIR)
                set(SNAPCOVE_OPENCV_LIB_DIR
                    "${SNAPCOVE_THIRD_PARTY_DIR}/opencv/lib")
            endif()
        elseif(APPLE)
            foreach(_snapCoveOpencvLib IN LISTS OpenCV_LIBS)
                if(IS_ABSOLUTE "${_snapCoveOpencvLib}")
                    get_filename_component(SNAPCOVE_OPENCV_LIB_DIR
                        "${_snapCoveOpencvLib}" DIRECTORY)
                    break()
                endif()
            endforeach()
            if(NOT SNAPCOVE_OPENCV_LIB_DIR)
                set(SNAPCOVE_OPENCV_LIB_DIR
                    "${SNAPCOVE_THIRD_PARTY_DIR}/opencv/lib")
            endif()
        endif()
        message(STATUS "SnapCove: 长截图匹配器使用内置 OpenCV ${OpenCV_VERSION}"
                       "（${SNAPCOVE_THIRD_PARTY_DIR}/opencv）")
    else()
        if(APPLE)
            message(FATAL_ERROR
                "SnapCove: 在 ${SNAPCOVE_THIRD_PARTY_DIR}/opencv 未找到可用的内置 "
                "OpenCV。macOS 的 dylib 需要在本机编译，请先执行 "
                "scripts/build-macos-deps.sh --arch <arm64|x86_64|universal>；"
                "或使用 -DSNAPCOVE_WITH_OPENCV=OFF 关闭 OpenCV 改用纯 Qt 匹配器。")
        else()
            message(FATAL_ERROR
                "SnapCove: 在 ${SNAPCOVE_THIRD_PARTY_DIR}/opencv 未找到可用的内置 "
                "OpenCV。请放入当前平台的预编译包，或使用 -DSNAPCOVE_WITH_OPENCV=OFF "
                "关闭 OpenCV 改用纯 Qt 匹配器。")
        endif()
    endif()
endif()

configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SnapCoveVersion.h.in"
    "${CMAKE_BINARY_DIR}/generated/snapcove/SnapCoveVersion.h"
    @ONLY)

add_subdirectory(libs/api)
add_subdirectory(libs/core)
add_subdirectory(libs/clipboard)
add_subdirectory(libs/platform)
add_subdirectory(libs/record)
add_subdirectory(libs/translate)
add_subdirectory(libs/ui)
if(SNAPCOVE_WITH_OCR)
    add_subdirectory(libs/ocr)
endif()
add_subdirectory(plugins/screenshot)
add_subdirectory(plugins/annotation)
add_subdirectory(plugins/pin)
add_subdirectory(plugins/translate)
add_subdirectory(apps/SnapCove)

if(SNAPCOVE_BUILD_TESTS)
    add_subdirectory(tools/longshot-target)
    if(SNAPCOVE_WITH_OCR)
        add_subdirectory(tools/ocr-probe)
    endif()
endif()

if(SNAPCOVE_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(InstallRequiredSystemLibraries)

set(CPACK_PACKAGE_NAME "SnapCove")
set(CPACK_PACKAGE_VENDOR "SnapCove")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "SnapCove screenshot and annotation tool")
set(CPACK_PACKAGE_VERSION "${PROJECT_VERSION}")
set(CPACK_PACKAGE_VERSION_MAJOR "${PROJECT_VERSION_MAJOR}")
set(CPACK_PACKAGE_VERSION_MINOR "${PROJECT_VERSION_MINOR}")
set(CPACK_PACKAGE_VERSION_PATCH "${PROJECT_VERSION_PATCH}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "SnapCove")


if(APPLE AND CMAKE_OSX_ARCHITECTURES AND CMAKE_OSX_ARCHITECTURES MATCHES ";")
    set(_snapCoveArch "universal")
else()
    if(APPLE AND CMAKE_OSX_ARCHITECTURES)
        set(_snapCoveArchRaw "${CMAKE_OSX_ARCHITECTURES}")
    elseif(NOT CMAKE_SYSTEM_PROCESSOR)

        message(FATAL_ERROR
            "无法确定目标架构（CMAKE_SYSTEM_PROCESSOR 为空），无法生成合规产物名；"
            "请在工具链文件中设置 CMAKE_SYSTEM_PROCESSOR。")
    else()
        set(_snapCoveArchRaw "${CMAKE_SYSTEM_PROCESSOR}")
    endif()
    string(STRIP "${_snapCoveArchRaw}" _snapCoveArchRaw)
    string(TOLOWER "${_snapCoveArchRaw}" _snapCoveArchLower)
    if(_snapCoveArchLower MATCHES "^(x86_64|amd64|x64|win64)$")
        set(_snapCoveArch "x86_64")
    elseif(_snapCoveArchLower MATCHES "^(aarch64|arm64)$")
        set(_snapCoveArch "aarch64")
    elseif(_snapCoveArchLower MATCHES "^(armv7l|armhf|armv7.*)$")
        set(_snapCoveArch "armv7l")
    else()
        message(FATAL_ERROR
            "不支持的产物命名架构 '${_snapCoveArchRaw}'（归一化后 '${_snapCoveArchLower}'）。"
            "允许值：x86_64|amd64|x64|win64 -> x86_64，aarch64|arm64 -> aarch64，"
            "armv7l|armhf|armv7.* -> armv7l。")
    endif()
endif()

if(WIN32)
    set(CPACK_GENERATOR "NSIS;ZIP;WIX")
    set(CPACK_PACKAGE_FILE_NAME
        "SnapCove-${PROJECT_VERSION}-Windows-${_snapCoveArch}")
    set(CPACK_NSIS_DISPLAY_NAME "SnapCove")
    set(CPACK_NSIS_PACKAGE_NAME "SnapCove")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_MODIFY_PATH OFF)
    set(CPACK_NSIS_MENU_LINKS "bin/SnapCove.exe" "SnapCove")
    set(CPACK_NSIS_UNINSTALL_NAME "Uninstall SnapCove")
    # MSI（WiX）：CI 安装 WiX Toolset 3.14 后由 cpack 生成，与 NSIS exe 并存。
    set(CPACK_WIX_UPGRADE_GUID "6F2D9B1A-3C4E-4A7B-9E25-8D1C0F7A5B64")
    set(CPACK_WIX_PROPERTY_ARPHELPLINK "https://github.com/snapcove/snapcove")
elseif(APPLE)
    set(CPACK_GENERATOR "DragNDrop;TGZ")
    set(CPACK_PACKAGE_FILE_NAME
        "SnapCove-${PROJECT_VERSION}-macOS-${_snapCoveArch}")
    set(CPACK_DMG_VOLUME_NAME "SnapCove")
    set(CPACK_DMG_FORMAT "UDZO")
    set(CPACK_DMG_DISABLE_APPLICATIONS_SYMLINK OFF)
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/branding/macos/SnapCove.icns")
        set(CPACK_PACKAGE_ICON
            "${CMAKE_CURRENT_SOURCE_DIR}/packaging/branding/macos/SnapCove.icns")
    endif()
    set(CPACK_PACKAGE_VENDOR "SnapCove")
    set(CPACK_PACKAGE_CONTACT "SnapCove")
else()
    set(CPACK_GENERATOR "TGZ;DEB;RPM")
    set(CPACK_PACKAGE_FILE_NAME
        "SnapCove-${PROJECT_VERSION}-Linux-${_snapCoveArch}")
    set(CPACK_DEBIAN_PACKAGE_NAME "snapcove")
    set(CPACK_PACKAGE_CONTACT "luckykoi <toluckykoi@163.com>")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "luckykoi <toluckykoi@163.com>")
    set(CPACK_PACKAGE_DESCRIPTION_SUMMARY
        "SnapCove：截图、标注、长截图、录屏、贴图、OCR、翻译与剪贴板历史工具")
    set(CPACK_DEBIAN_PACKAGE_HOMEPAGE "https://github.com/toluckykoi/SnapCove")


    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "libc6 (>= 2.35), libstdc++6 (>= 12), libglib2.0-0, zlib1g, libgl1, libegl1, libopengl0, libfontconfig1, libfreetype6, libx11-6, libx11-xcb1, libxcomposite1, libxext6, libxfixes3, libxi6, libxtst6, libxkbcommon0, libxkbcommon-x11-0, libdbus-1-3, libpulse0, libatspi2.0-0, libgssapi-krb5-2, libcups2, libxcb1, libxcb-cursor0, libxcb-icccm4, libxcb-image0, libxcb-keysyms1, libxcb-randr0, libxcb-render0, libxcb-render-util0, libxcb-shape0, libxcb-shm0, libxcb-sync1, libxcb-util1, libxcb-xfixes0, libxcb-xkb1")
    set(CPACK_DEBIAN_PACKAGE_SECTION "graphics")
    set(CPACK_DEBIAN_PACKAGE_DESCRIPTION
        "SnapCove: screenshot, annotation, recording and long-screenshot tool.")
    set(CPACK_RPM_PACKAGE_NAME "snapcove")
    set(CPACK_RPM_PACKAGE_SUMMARY "SnapCove screenshot and annotation tool")
    set(CPACK_RPM_PACKAGE_DESCRIPTION
        "SnapCove: screenshot, annotation, recording and long-screenshot tool.")
    set(CPACK_RPM_PACKAGE_LICENSE "Apache-2.0")
    set(CPACK_RPM_PACKAGE_GROUP "Applications/Graphics")
    set(CPACK_RPM_PACKAGE_REQUIRES "glibc, libstdc++")
    set(CPACK_RPM_PACKAGE_RELOCATABLE OFF)

    set(CPACK_PACKAGING_INSTALL_PREFIX "${CMAKE_INSTALL_PREFIX}")

    set(SNAPCOVE_DESKTOP_EXEC "${CMAKE_INSTALL_PREFIX}/bin/SnapCove")
    set(SNAPCOVE_DESKTOP_ICON
        "${CMAKE_INSTALL_PREFIX}/share/icons/hicolor/256x256/apps/snapcove.png")
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/snapcove.desktop.in"
        "${CMAKE_BINARY_DIR}/generated/snapcove.desktop"
        @ONLY)

    install(FILES "${CMAKE_BINARY_DIR}/generated/snapcove.desktop"
            DESTINATION share/applications
            RENAME snapcove.desktop)
    install(PROGRAMS "${CMAKE_CURRENT_SOURCE_DIR}/packaging/snapcove-desktop-entry.sh"
            DESTINATION bin
            RENAME snapcove-desktop-entry)
    install(FILES "${CMAKE_CURRENT_SOURCE_DIR}/packaging/branding/snapcove-app-icon.svg"
            DESTINATION share/icons/hicolor/scalable/apps
            RENAME snapcove.svg)
    foreach(_snapCoveIconSize 16 20 24 32 40 48 64 128 256 512 1024)
        install(FILES
                "${CMAKE_CURRENT_SOURCE_DIR}/packaging/branding/png/snapcove-${_snapCoveIconSize}.png"
                DESTINATION
                "share/icons/hicolor/${_snapCoveIconSize}x${_snapCoveIconSize}/apps"
                RENAME snapcove.png)
    endforeach()

    # 星火应用商店要求 .desktop 位于 /usr/share/applications、图标位于
    # /usr/share/icons/hicolor；CPack 的绝对 DESTINATION 会直接写入宿主机，
    # 因此在 DEB 暂存阶段由预构建脚本额外注入这些系统级文件，
    # /opt/snapcove 原有布局与 TGZ/RPM 均不受影响。
    configure_file(
        "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/cpack_pre_build.cmake.in"
        "${CMAKE_BINARY_DIR}/generated/linux/cpack_pre_build.cmake"
        @ONLY)
    set(CPACK_PRE_BUILD_SCRIPTS
        "${CMAKE_BINARY_DIR}/generated/linux/cpack_pre_build.cmake")

    file(MAKE_DIRECTORY "${CMAKE_BINARY_DIR}/generated/linux")
    foreach(script postinst prerm postrm)
        configure_file(
            "${CMAKE_CURRENT_SOURCE_DIR}/packaging/linux/${script}.in"
            "${CMAKE_BINARY_DIR}/generated/linux/${script}"
            @ONLY
            FILE_PERMISSIONS
                OWNER_READ OWNER_WRITE OWNER_EXECUTE
                GROUP_READ GROUP_EXECUTE
                WORLD_READ WORLD_EXECUTE)
    endforeach()
    set(CPACK_DEBIAN_PACKAGE_CONTROL_EXTRA
        "${CMAKE_BINARY_DIR}/generated/linux/postinst;${CMAKE_BINARY_DIR}/generated/linux/prerm;${CMAKE_BINARY_DIR}/generated/linux/postrm")
    set(CPACK_RPM_POST_INSTALL_SCRIPT_FILE
        "${CMAKE_BINARY_DIR}/generated/linux/postinst")
    set(CPACK_RPM_PRE_UNINSTALL_SCRIPT_FILE
        "${CMAKE_BINARY_DIR}/generated/linux/prerm")
    set(CPACK_RPM_POST_UNINSTALL_SCRIPT_FILE
        "${CMAKE_BINARY_DIR}/generated/linux/postrm")
endif()

include(CPack)
