add_library(snapcove_plugin_annotation STATIC
    include/snapcove/SnapCoveAnnotationPlugin.h
    include/snapcove/SnapCoveAnnotationTools.h
    include/snapcove/SnapCoveArrowAnnotationItem.h
    include/snapcove/SnapCoveMagnifierAnnotationItem.h
    include/snapcove/SnapCoveNumberAnnotationItem.h
    include/snapcove/SnapCovePathPixelateAnnotationItem.h
    include/snapcove/SnapCovePixelateAnnotationItem.h
    include/snapcove/SnapCovePolylineAnnotationItem.h
    include/snapcove/SnapCoveShapeAnnotationItem.h
    include/snapcove/SnapCoveStrokeAnnotationItem.h
    include/snapcove/SnapCoveTextAnnotationItem.h
    include/snapcove/SnapCoveWatermarkAnnotationItem.h
    src/SnapCoveAnnotationPlugin.cpp
    src/SnapCoveAnnotationPaintUtils.cpp
    src/SnapCoveAnnotationPaintUtils.h
    src/SnapCoveAnnotationTools.cpp
    src/SnapCoveArrowAnnotationItem.cpp
    src/SnapCoveMagnifierAnnotationItem.cpp
    src/SnapCoveNumberAnnotationItem.cpp
    src/SnapCovePathPixelateAnnotationItem.cpp
    src/SnapCovePixelateUtils.cpp
    src/SnapCovePixelateAnnotationItem.cpp
    src/SnapCovePolylineAnnotationItem.cpp
    src/SnapCoveShapeAnnotationItem.cpp
    src/SnapCoveStrokeAnnotationItem.cpp
    src/SnapCoveTextAnnotationItem.cpp
    src/SnapCoveWatermarkAnnotationItem.cpp)

target_include_directories(snapcove_plugin_annotation
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_plugin_annotation
    PUBLIC
        snapcove_api
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets)

snapCoveConfigureTarget(snapcove_plugin_annotation)
