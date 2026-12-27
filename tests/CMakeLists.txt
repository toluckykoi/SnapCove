snapCoveAddQtTest(snapcove_test_config
    SOURCES test_config.cpp
    LIBRARIES snapcove_core)

snapCoveAddQtTest(snapcove_test_translation
    SOURCES test_translation.cpp
    LIBRARIES snapcove_core)
target_sources(snapcove_test_translation PRIVATE
    "${CMAKE_SOURCE_DIR}/apps/SnapCove/resources/snapcove.qrc")

snapCoveAddQtTest(snapcove_test_plugin_host
    SOURCES test_plugin_host.cpp
    LIBRARIES snapcove_core)

snapCoveAddQtTest(snapcove_test_coordinate_mapper
    SOURCES test_coordinate_mapper.cpp
    LIBRARIES snapcove_platform)

snapCoveAddQtTest(snapcove_test_window_detector
    SOURCES test_window_detector.cpp
    LIBRARIES snapcove_platform)

snapCoveAddQtTest(snapcove_test_selection_controller
    SOURCES test_selection_controller.cpp
    LIBRARIES snapcove_ui)

snapCoveAddQtTest(snapcove_test_selection_history
    SOURCES test_selection_history.cpp
    LIBRARIES snapcove_ui)

snapCoveAddQtTest(snapcove_test_output_service
    SOURCES test_output_service.cpp
    LIBRARIES snapcove_ui snapcove_core)

snapCoveAddQtTest(snapcove_test_translate
    SOURCES test_translate.cpp
    LIBRARIES snapcove_translate snapcove_core)

snapCoveAddQtTest(snapcove_test_translate_window
    SOURCES test_translate_window.cpp
    LIBRARIES snapcove_plugin_translate snapcove_ui snapcove_core)

snapCoveAddQtTest(snapcove_test_translate_plugin
    SOURCES test_translate_plugin.cpp
    LIBRARIES snapcove_plugin_translate snapcove_core)

snapCoveAddQtTest(snapcove_test_annotation
    SOURCES test_annotation.cpp
    LIBRARIES snapcove_ui snapcove_core snapcove_plugin_annotation)

snapCoveAddQtTest(snapcove_test_history
    SOURCES test_history.cpp
    LIBRARIES snapcove_core)

snapCoveAddQtTest(snapcove_test_clipboard_storage
    SOURCES test_clipboard_storage.cpp
    LIBRARIES snapcove_clipboard)

snapCoveAddQtTest(snapcove_test_clipboard_roundtrip
    SOURCES test_clipboard_roundtrip.cpp
    LIBRARIES snapcove_ui snapcove_clipboard)
if(WIN32)
    set(_snapCoveDesktopPlatform windows)
    set(_snapCoveDesktopFontDir "C:/Windows/Fonts")
elseif(APPLE)
    set(_snapCoveDesktopPlatform cocoa)
    set(_snapCoveDesktopFontDir "/System/Library/Fonts")
else()
    set(_snapCoveDesktopPlatform xcb)
    set(_snapCoveDesktopFontDir "/usr/share/fonts")
endif()
set(_snapCoveClipboardTestEnvironment
    "QT_QPA_PLATFORM=set:${_snapCoveDesktopPlatform}"
    "QT_QPA_FONTDIR=set:${_snapCoveDesktopFontDir}"
    "PATH=path_list_prepend:${SNAPCOVE_QT_BIN_DIR}"
    "PATH=path_list_prepend:${SNAPCOVE_OPENCV_BIN_DIR}"
    "PATH=path_list_prepend:${SNAPCOVE_FFMPEG_BIN_DIR}")
if(APPLE)
    foreach(_snapCoveTestLibDir IN ITEMS
            "${SNAPCOVE_FFMPEG_ROOT}/lib" "${SNAPCOVE_OPENCV_LIB_DIR}")
        if(_snapCoveTestLibDir)
            list(APPEND _snapCoveClipboardTestEnvironment
                 "DYLD_LIBRARY_PATH=path_list_prepend:${_snapCoveTestLibDir}")
        endif()
    endforeach()
    if(SNAPCOVE_QT_BIN_DIR)
        list(APPEND _snapCoveClipboardTestEnvironment
             "DYLD_FRAMEWORK_PATH=path_list_prepend:${SNAPCOVE_QT_BIN_DIR}")
    endif()
endif()
set_tests_properties(snapcove_test_clipboard_roundtrip PROPERTIES
    ENVIRONMENT_MODIFICATION "${_snapCoveClipboardTestEnvironment}")

snapCoveAddQtTest(snapcove_test_quick_paste_preview
    SOURCES test_quick_paste_preview.cpp
    LIBRARIES snapcove_ui snapcove_clipboard)

snapCoveAddQtTest(snapcove_test_quick_paste_style
    SOURCES test_quick_paste_style.cpp
    LIBRARIES snapcove_ui)

set_tests_properties(snapcove_test_window_detector PROPERTIES
    ENVIRONMENT_MODIFICATION "${_snapCoveClipboardTestEnvironment}")

snapCoveAddQtTest(snapcove_test_settings_dialog
    SOURCES test_settings_dialog.cpp
    LIBRARIES snapcove_ui snapcove_core)

snapCoveAddQtTest(snapcove_test_pin
    SOURCES test_pin.cpp
    LIBRARIES snapcove_plugin_pin snapcove_api snapcove_ui Qt6::Widgets)

if(SNAPCOVE_WITH_OCR)
    snapCoveAddQtTest(snapcove_test_ocr
        SOURCES test_ocr.cpp
        LIBRARIES snapcove_ocr)
    if(WIN32 AND SNAPCOVE_OCR_DIRECTML)
        add_custom_command(TARGET snapcove_test_ocr POST_BUILD
            COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                    "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/runtimes/win-x64/native/onnxruntime.dll"
                    "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/runtimes/win-x64/native/onnxruntime_providers_shared.dll"
                    "$<TARGET_FILE_DIR:snapcove_test_ocr>"
            COMMENT "复制 ONNX Runtime DirectML 运行库到 OCR 测试目录")
    endif()
endif()

snapCoveAddQtTest(snapcove_test_long_shot
    SOURCES test_long_shot.cpp
    LIBRARIES snapcove_ui)

snapCoveAddQtTest(snapcove_test_record
    SOURCES test_record.cpp
    LIBRARIES snapcove_record)

qt_add_executable(snapcove_bench_stitcher bench_stitcher.cpp)
snapCoveConfigureTarget(snapcove_bench_stitcher)
target_link_libraries(snapcove_bench_stitcher PRIVATE
    Qt6::Core
    Qt6::Gui
    snapcove_ui)
set_target_properties(snapcove_bench_stitcher PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tests"
    WIN32_EXECUTABLE OFF)

qt_add_executable(snapcove_bench_steps bench_steps.cpp)
snapCoveConfigureTarget(snapcove_bench_steps)
target_link_libraries(snapcove_bench_steps PRIVATE Qt6::Core Qt6::Gui snapcove_ui)
set_target_properties(snapcove_bench_steps PROPERTIES RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tests")

qt_add_executable(snapcove_bench_capture bench_capture.cpp)
snapCoveConfigureTarget(snapcove_bench_capture)
target_link_libraries(snapcove_bench_capture PRIVATE
    Qt6::Core
    Qt6::Gui
    snapcove_platform)
set_target_properties(snapcove_bench_capture PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tests"
    WIN32_EXECUTABLE OFF)

if(UNIX AND NOT APPLE)
    qt_add_executable(snapcove_longshot_probe longshot_probe.cpp)
    snapCoveConfigureTarget(snapcove_longshot_probe)
    target_link_libraries(snapcove_longshot_probe PRIVATE
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        snapcove_ui)
    set_target_properties(snapcove_longshot_probe PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tests"
        WIN32_EXECUTABLE OFF)
endif()

set(SNAPCOVE_TEST_TARGETS
    snapcove_test_config
    snapcove_test_plugin_host
    snapcove_test_coordinate_mapper
    snapcove_test_window_detector
    snapcove_test_selection_controller
    snapcove_test_selection_history
    snapcove_test_output_service
    snapcove_test_translate
    snapcove_test_translate_window
    snapcove_test_translate_plugin
    snapcove_test_annotation
    snapcove_test_history
    snapcove_test_clipboard_storage
    snapcove_test_clipboard_roundtrip
    snapcove_test_quick_paste_style
    snapcove_test_settings_dialog
    snapcove_test_pin
    snapcove_test_long_shot
    snapcove_test_record)

if(SNAPCOVE_WITH_OCR)
    list(APPEND SNAPCOVE_TEST_TARGETS snapcove_test_ocr)
endif()

foreach(snapCoveTestTarget IN LISTS SNAPCOVE_TEST_TARGETS)
    set_tests_properties(${snapCoveTestTarget} PROPERTIES TIMEOUT 120)
endforeach()
