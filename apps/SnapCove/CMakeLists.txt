qt_add_executable(SnapCove
    src/main.cpp
    src/SnapCoveApplication.cpp
    src/SnapCoveRecordE2eVerify.cpp
    include/SnapCoveApplication.h
    include/SnapCoveRecordE2eVerify.h
    resources/snapcove.qrc)

target_include_directories(SnapCove
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/include)

if(MSVC OR APPLE)
    target_link_libraries(SnapCove
        PRIVATE
            snapcove_ui
            snapcove_platform
            snapcove_record
            snapcove_core
            snapcove_api
            "$<LINK_LIBRARY:WHOLE_ARCHIVE,snapcove_plugin_screenshot>"
            "$<LINK_LIBRARY:WHOLE_ARCHIVE,snapcove_plugin_annotation>"
            "$<LINK_LIBRARY:WHOLE_ARCHIVE,snapcove_plugin_pin>"
            "$<LINK_LIBRARY:WHOLE_ARCHIVE,snapcove_plugin_translate>"
            Qt6::Concurrent
            Qt6::Widgets
            Qt6::Network)
else()
    target_link_libraries(SnapCove
        PRIVATE
            snapcove_ui
            snapcove_platform
            snapcove_record
            snapcove_core
            snapcove_api
            -Wl,--whole-archive
            snapcove_plugin_screenshot
            snapcove_plugin_annotation
            snapcove_plugin_pin
            snapcove_plugin_translate
            -Wl,--no-whole-archive
            Qt6::Concurrent
            Qt6::Widgets
            Qt6::Network)
endif()

if(WIN32)
    target_link_libraries(SnapCove PRIVATE psapi delayimp)
    target_link_options(SnapCove PRIVATE
        /DELAYLOAD:opencv_world4140.dll
        /DELAYLOAD:avcodec-63.dll
        /DELAYLOAD:avformat-63.dll
        /DELAYLOAD:avutil-61.dll
        /DELAYLOAD:swscale-10.dll
        /DELAYLOAD:onnxruntime.dll)
    target_sources(SnapCove PRIVATE
        "${CMAKE_SOURCE_DIR}/packaging/windows/SnapCove.rc")
endif()

set_target_properties(SnapCove PROPERTIES
    OUTPUT_NAME "SnapCove"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    WIN32_EXECUTABLE OFF)

if(MSVC)
    target_compile_options(SnapCove PRIVATE /wd4828)
endif()

if(APPLE)
    set(SNAPCOVE_MACOS_BUNDLE_IDENTIFIER "com.snapcove.app")
    set(SNAPCOVE_MACOS_BUNDLE_VERSION "${PROJECT_VERSION}")
    if(NOT DEFINED SNAPCOVE_MACOS_DEPLOYMENT_TARGET)
        set(SNAPCOVE_MACOS_DEPLOYMENT_TARGET "${CMAKE_OSX_DEPLOYMENT_TARGET}")
    endif()
    if(NOT SNAPCOVE_MACOS_DEPLOYMENT_TARGET)
        set(SNAPCOVE_MACOS_DEPLOYMENT_TARGET "12.0")
    endif()
    set(SNAPCOVE_MACOS_INFO_PLIST
        "${CMAKE_BINARY_DIR}/generated/macos/Info.plist")
    configure_file(
        "${CMAKE_SOURCE_DIR}/packaging/macos/Info.plist.in"
        "${SNAPCOVE_MACOS_INFO_PLIST}"
        @ONLY)

    set_target_properties(SnapCove PROPERTIES
        MACOSX_BUNDLE TRUE
        MACOSX_BUNDLE_INFO_PLIST "${SNAPCOVE_MACOS_INFO_PLIST}"
        MACOSX_BUNDLE_GUI_IDENTIFIER "${SNAPCOVE_MACOS_BUNDLE_IDENTIFIER}"
        MACOSX_BUNDLE_BUNDLE_NAME "SnapCove"
        MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
        MACOSX_BUNDLE_SHORT_VERSION_STRING "${PROJECT_VERSION}")

    set(_snapCoveIcns "${CMAKE_SOURCE_DIR}/packaging/branding/macos/SnapCove.icns")
    if(EXISTS "${_snapCoveIcns}")
        set_source_files_properties("${_snapCoveIcns}" PROPERTIES
            MACOSX_PACKAGE_LOCATION "Resources")
        target_sources(SnapCove PRIVATE "${_snapCoveIcns}")
        set_target_properties(SnapCove PROPERTIES
            MACOSX_BUNDLE_ICON_FILE "SnapCove.icns")
    else()
        message(STATUS
            "SnapCove: 未找到 packaging/branding/macos/SnapCove.icns，macOS 包将使用系统默认图标。"
            "可在 macOS 上运行 scripts/make-macos-icon.sh 生成。")
    endif()

    if(SNAPCOVE_FFMPEG_ROOT OR SNAPCOVE_OPENCV_LIB_DIR)
        set(_snapCoveBundleFfmpegLibDir "")
        if(SNAPCOVE_FFMPEG_ROOT)
            set(_snapCoveBundleFfmpegLibDir "${SNAPCOVE_FFMPEG_ROOT}/lib")
        endif()
        add_custom_command(TARGET SnapCove POST_BUILD
            COMMAND "${CMAKE_COMMAND}"
                    -DSNAPCOVE_BUNDLE="$<TARGET_BUNDLE_DIR:SnapCove>"
                    -DSNAPCOVE_BUNDLE_IDENTIFIER="${SNAPCOVE_MACOS_BUNDLE_IDENTIFIER}"
                    -DSNAPCOVE_FFMPEG_LIB_DIR="${_snapCoveBundleFfmpegLibDir}"
                    -DSNAPCOVE_OPENCV_LIB_DIR="${SNAPCOVE_OPENCV_LIB_DIR}"
                    -P "${CMAKE_SOURCE_DIR}/cmake/SnapCoveBundleMacDylibs.cmake"
            COMMENT "把 FFmpeg / OpenCV 动态库拷进 SnapCove.app 并改写 install_name")
    endif()
endif()

snapCoveConfigureTarget(SnapCove)

if(UNIX AND NOT APPLE)
    set(_snapCoveRuntimeLibDirs "${SNAPCOVE_FFMPEG_ROOT}/lib")
    if(SNAPCOVE_OPENCV_LIB_DIR)
        list(APPEND _snapCoveRuntimeLibDirs "${SNAPCOVE_OPENCV_LIB_DIR}")
    endif()
    set_target_properties(SnapCove PROPERTIES
        BUILD_RPATH "${_snapCoveRuntimeLibDirs}"
        INSTALL_RPATH "$ORIGIN/../lib")
    file(GLOB _snapCoveFfmpegSharedLibs
        "${SNAPCOVE_FFMPEG_ROOT}/lib/libav*.so.*"
        "${SNAPCOVE_FFMPEG_ROOT}/lib/libsw*.so.*")
    if(_snapCoveFfmpegSharedLibs)
        install(FILES ${_snapCoveFfmpegSharedLibs} DESTINATION lib)
    endif()
    if(SNAPCOVE_OPENCV_LIB_DIR)
        file(GLOB _snapCoveOpencvSharedLibs
            "${SNAPCOVE_OPENCV_LIB_DIR}/libopencv_*.so.*")
        if(_snapCoveOpencvSharedLibs)
            install(FILES ${_snapCoveOpencvSharedLibs} DESTINATION lib)
        endif()
    endif()
endif()

if(WIN32)
if(SNAPCOVE_OPENCV_RUNTIME_DLLS)
    foreach(_snapCoveOpencvDll IN LISTS SNAPCOVE_OPENCV_RUNTIME_DLLS)
        get_filename_component(_snapCoveOpencvDllName
            "${_snapCoveOpencvDll}" NAME)
        add_custom_command(TARGET SnapCove POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${_snapCoveOpencvDll}"
                    "$<TARGET_FILE_DIR:SnapCove>/${_snapCoveOpencvDllName}"
            COMMENT "复制 ${_snapCoveOpencvDllName} 到运行目录")
    endforeach()
    install(FILES ${SNAPCOVE_OPENCV_RUNTIME_DLLS} DESTINATION bin)
endif()

get_filename_component(_snapCoveFfmpegBinDir
    "${SNAPCOVE_FFMPEG_ROOT}/bin" ABSOLUTE)
file(GLOB _snapCoveFfmpegRuntimeDlls "${_snapCoveFfmpegBinDir}/av*.dll"
    "${_snapCoveFfmpegBinDir}/sw*.dll")
if(_snapCoveFfmpegRuntimeDlls)
    foreach(_snapCoveFfmpegDll IN LISTS _snapCoveFfmpegRuntimeDlls)
        get_filename_component(_snapCoveFfmpegDllName "${_snapCoveFfmpegDll}" NAME)
        add_custom_command(TARGET SnapCove POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${_snapCoveFfmpegDll}"
                    "$<TARGET_FILE_DIR:SnapCove>/${_snapCoveFfmpegDllName}"
            COMMENT "复制 ${_snapCoveFfmpegDllName} 到运行目录")
    endforeach()
    install(FILES ${_snapCoveFfmpegRuntimeDlls} DESTINATION bin)
endif()
endif()

install(TARGETS SnapCove
    BUNDLE DESTINATION .
    RUNTIME DESTINATION bin)
install(FILES "${CMAKE_SOURCE_DIR}/README.md" DESTINATION .)

if(SNAPCOVE_WITH_OCR)
    set(_snapCoveOcrModelFiles
        "${SNAPCOVE_OCR_MODEL_DIR}/PP-OCRv6_det_medium.onnx"
        "${SNAPCOVE_OCR_MODEL_DIR}/PP-OCRv6_rec_medium.onnx"
        "${SNAPCOVE_OCR_MODEL_DIR}/ppocrv6_dict.txt"
        "${SNAPCOVE_OCR_MODEL_DIR}/ch_PP-LCNet_x1_0_textline_ori_cls_server.onnx")
    add_custom_command(TARGET SnapCove POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "$<TARGET_FILE_DIR:SnapCove>/models/rapidocr"
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                ${_snapCoveOcrModelFiles}
                "$<TARGET_FILE_DIR:SnapCove>/models/rapidocr"
        COMMENT "复制 RapidOCR PP-OCRv6 medium 模型到运行目录")
    if(APPLE)
        install(FILES ${_snapCoveOcrModelFiles}
            DESTINATION "SnapCove.app/Contents/Resources/models/rapidocr")
    else()
        install(FILES ${_snapCoveOcrModelFiles}
            DESTINATION bin/models/rapidocr)
    endif()

    if(SNAPCOVE_OCR_DIRECTML)
        set(_snapCoveOrtRuntimeDlls
            "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/runtimes/${SNAPCOVE_OCR_ORT_RUNTIME_DIR}/native/onnxruntime.dll"
            "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/runtimes/${SNAPCOVE_OCR_ORT_RUNTIME_DIR}/native/onnxruntime_providers_shared.dll")
        add_custom_command(TARGET SnapCove POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    ${_snapCoveOrtRuntimeDlls}
                    "$<TARGET_FILE_DIR:SnapCove>"
            COMMENT "复制 ONNX Runtime DirectML 运行库到运行目录")
        install(FILES ${_snapCoveOrtRuntimeDlls} DESTINATION bin)
    endif()
endif()

qt_generate_deploy_app_script(
    TARGET SnapCove
    OUTPUT_SCRIPT snapcove_deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT ${snapcove_deploy_script})

# Qt 部署脚本会把 qtbase_*.qm 与 qt_*.qm 合并为 qt_<locale>.qm（含跨 catalog 依赖），
# QTranslator 加载这种合并文件会因依赖缺失返回 false，导致 QLineEdit/QTextEdit 等标准
# 右键菜单始终英文。这里随包携带未合并的 qtbase_*.qm，供 SnapCoveTranslationService 直接加载。
set(_snapCoveQtTranslationsDir "")
if(QT6_INSTALL_TRANSLATIONS)
    if(IS_ABSOLUTE "${QT6_INSTALL_TRANSLATIONS}")
        set(_snapCoveQtTranslationsDir "${QT6_INSTALL_TRANSLATIONS}")
    elseif(QT6_INSTALL_PREFIX)
        get_filename_component(_snapCoveQtTranslationsDir
            "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_TRANSLATIONS}" ABSOLUTE)
    endif()
endif()
if(NOT _snapCoveQtTranslationsDir AND Qt6_DIR)
    get_filename_component(_snapCoveQtPrefix "${Qt6_DIR}/../../.." ABSOLUTE)
    set(_snapCoveQtTranslationsDir "${_snapCoveQtPrefix}/translations")
endif()
if(_snapCoveQtTranslationsDir AND EXISTS "${_snapCoveQtTranslationsDir}")
    set(_snapCoveQtBaseTranslationFiles "")
    foreach(_locale zh_CN zh_TW ja ko ru de)
        set(_qm "${_snapCoveQtTranslationsDir}/qtbase_${_locale}.qm")
        if(EXISTS "${_qm}")
            list(APPEND _snapCoveQtBaseTranslationFiles "${_qm}")
        else()
            message(WARNING "SnapCove: 未找到 Qt 翻译文件 ${_qm}")
        endif()
    endforeach()
    if(_snapCoveQtBaseTranslationFiles)
        if(APPLE)
            set(_snapCoveQtTranslationsDest "SnapCove.app/Contents/Resources/translations")
        elseif(WIN32)
            set(_snapCoveQtTranslationsDest "bin/translations")
        else()
            set(_snapCoveQtTranslationsDest "translations")
        endif()
        install(FILES ${_snapCoveQtBaseTranslationFiles}
            DESTINATION "${_snapCoveQtTranslationsDest}")
    endif()
else()
    message(WARNING
        "SnapCove: 未找到 Qt 翻译目录（QT6_INSTALL_TRANSLATIONS=${QT6_INSTALL_TRANSLATIONS}），"
        "标准控件右键菜单可能无法跟随界面语言。")
endif()


if(UNIX AND NOT APPLE)
    set(_snapCoveQtPluginsDir "")
    if(QT6_INSTALL_PLUGINS)
        if(IS_ABSOLUTE "${QT6_INSTALL_PLUGINS}")
            set(_snapCoveQtPluginsDir "${QT6_INSTALL_PLUGINS}")
        elseif(QT6_INSTALL_PREFIX)
            get_filename_component(_snapCoveQtPluginsDir
                "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_PLUGINS}" ABSOLUTE)
        endif()
    endif()
    if(NOT _snapCoveQtPluginsDir AND Qt6_DIR)
        get_filename_component(_snapCoveQtPrefix
            "${Qt6_DIR}/../../.." ABSOLUTE)
        set(_snapCoveQtPluginsDir "${_snapCoveQtPrefix}/plugins")
    endif()

    if(_snapCoveQtPluginsDir
            AND EXISTS "${_snapCoveQtPluginsDir}/platforminputcontexts")
        message(STATUS
            "SnapCove: 安装 Qt 输入法插件自 ${_snapCoveQtPluginsDir}/platforminputcontexts")
        install(DIRECTORY "${_snapCoveQtPluginsDir}/platforminputcontexts/"
            DESTINATION plugins/platforminputcontexts
            FILES_MATCHING
            PATTERN "libibusplatforminputcontextplugin.so"
            PATTERN "libcomposeplatforminputcontextplugin.so")
    else()
        message(WARNING
            "SnapCove: 未找到 Qt platforminputcontexts 插件目录"
            "（QT6_INSTALL_PLUGINS=${QT6_INSTALL_PLUGINS}），"
            "Linux 下中文输入法可能无法工作。")
    endif()

    if(_snapCoveQtPluginsDir
            AND EXISTS "${_snapCoveQtPluginsDir}/platforms/libqoffscreen.so")
        message(STATUS
            "SnapCove: 安装 Qt offscreen 平台插件自 ${_snapCoveQtPluginsDir}/platforms")
        install(FILES "${_snapCoveQtPluginsDir}/platforms/libqoffscreen.so"
            DESTINATION plugins/platforms)
    else()
        message(WARNING
            "SnapCove: 未找到 Qt offscreen 平台插件"
            "（${_snapCoveQtPluginsDir}/platforms/libqoffscreen.so），"
            "无头环境 QT_QPA_PLATFORM=offscreen 将无法启动。")
    endif()

    if(_snapCoveQtPluginsDir
            AND EXISTS "${_snapCoveQtPluginsDir}/platforms/libqwayland-generic.so")
        message(STATUS
            "SnapCove: 安装 Qt Wayland 平台插件自 ${_snapCoveQtPluginsDir}")
        foreach(_plugin
                platforms/libqwayland-generic.so
                platforms/libqwayland-egl.so)
            if(EXISTS "${_snapCoveQtPluginsDir}/${_plugin}")
                install(FILES "${_snapCoveQtPluginsDir}/${_plugin}"
                    DESTINATION plugins/platforms)
            endif()
        endforeach()
        foreach(_pluginDir
                wayland-decoration-client
                wayland-graphics-integration-client
                wayland-shell-integration)
            if(EXISTS "${_snapCoveQtPluginsDir}/${_pluginDir}")
                install(DIRECTORY "${_snapCoveQtPluginsDir}/${_pluginDir}/"
                    DESTINATION "plugins/${_pluginDir}"
                    FILES_MATCHING PATTERN "*.so")
            endif()
        endforeach()
        set(_snapCoveQtLibDir "")
        if(QT6_INSTALL_LIBS)
            if(IS_ABSOLUTE "${QT6_INSTALL_LIBS}")
                set(_snapCoveQtLibDir "${QT6_INSTALL_LIBS}")
            elseif(QT6_INSTALL_PREFIX)
                get_filename_component(_snapCoveQtLibDir
                    "${QT6_INSTALL_PREFIX}/${QT6_INSTALL_LIBS}" ABSOLUTE)
            endif()
        endif()
        if(NOT _snapCoveQtLibDir AND Qt6_DIR)
            get_filename_component(_snapCoveQtLibDir
                "${Qt6_DIR}/../../../lib" ABSOLUTE)
        endif()
        if(_snapCoveQtLibDir)
            file(GLOB _snapCoveWaylandLibs
                "${_snapCoveQtLibDir}/libQt6WaylandClient.so.6*"
                "${_snapCoveQtLibDir}/libQt6WaylandEglClientHwIntegration.so.6*")
            if(_snapCoveWaylandLibs)
                install(FILES ${_snapCoveWaylandLibs} DESTINATION lib)
            endif()
        endif()
    else()
        message(WARNING
            "SnapCove: 未找到 Qt Wayland 平台插件"
            "（${_snapCoveQtPluginsDir}/platforms/libqwayland-generic.so），"
            "Wayland 会话将无法启动。")
    endif()
endif()
