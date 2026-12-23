qt_add_executable(snapcove_ocr_probe main.cpp)
snapCoveConfigureTarget(snapcove_ocr_probe)
target_link_libraries(snapcove_ocr_probe PRIVATE
    Qt6::Core
    Qt6::Gui
    snapcove_ocr)
set_target_properties(snapcove_ocr_probe PROPERTIES
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tools"
    WIN32_EXECUTABLE OFF)

if(WIN32 AND SNAPCOVE_OCR_DIRECTML)
    add_custom_command(TARGET snapcove_ocr_probe POST_BUILD
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/runtimes/win-x64/native/onnxruntime.dll"
                "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/runtimes/win-x64/native/onnxruntime_providers_shared.dll"
                "$<TARGET_FILE_DIR:snapcove_ocr_probe>"
        COMMENT "复制 ONNX Runtime DirectML 运行库到 OCR 工具目录")
endif()
