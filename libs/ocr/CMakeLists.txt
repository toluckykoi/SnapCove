add_library(snapcove_ocr STATIC
    include/snapcove/SnapCoveOcrEngine.h
    include/snapcove/SnapCoveOcrSelection.h
    include/snapcove/SnapCoveOcrService.h
    include/snapcove/SnapCoveOcrTypes.h
    src/SnapCoveOcrBackend.h
    src/SnapCoveOcrEngine.cpp
    src/SnapCoveOcrRapidBackend.cpp
    src/SnapCoveOcrSelection.cpp
    src/SnapCoveOcrService.cpp
    src/SnapCoveOcrTypes.cpp)

if(SNAPCOVE_OCR_DIRECTML)
    target_sources(snapcove_ocr PRIVATE
        src/SnapCoveOcrDirectMlBackend.cpp)
else()
    target_sources(snapcove_ocr PRIVATE
        src/SnapCoveOcrDirectMlStub.cpp)
endif()

target_include_directories(snapcove_ocr
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_ocr
    PUBLIC
        snapcove_core
        Qt6::Core
        Qt6::Gui
        ppocr)

if(SNAPCOVE_OCR_DIRECTML)
    target_include_directories(snapcove_ocr
        PRIVATE
            "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/build/native/include"
            "${CMAKE_SOURCE_DIR}/third_party/rapidocrlite/src")
    target_link_libraries(snapcove_ocr
        PRIVATE
            "${SNAPCOVE_OCR_ORT_PACKAGE_DIR}/runtimes/${SNAPCOVE_OCR_ORT_RUNTIME_DIR}/native/onnxruntime.lib"
            dxgi)
    target_compile_definitions(snapcove_ocr PRIVATE
        SNAPCOVE_OCR_DIRECTML=1)
endif()

file(TO_CMAKE_PATH "${SNAPCOVE_OCR_MODEL_DIR}" _snapCoveOcrModelDirCmake)
target_compile_definitions(snapcove_ocr PRIVATE
    SNAPCOVE_OCR_MODEL_SOURCE_DIR="${_snapCoveOcrModelDirCmake}")

snapCoveConfigureTarget(snapcove_ocr)
