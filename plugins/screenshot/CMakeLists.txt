add_library(snapcove_plugin_screenshot STATIC
    include/snapcove/SnapCoveScreenshotPlugin.h
    include/snapcove/SnapCoveLongShotFileWriter.h
    src/SnapCoveScreenshotPlugin.cpp
    src/SnapCoveLongShotFileWriter.cpp)

target_include_directories(snapcove_plugin_screenshot
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_plugin_screenshot
    PUBLIC
        snapcove_api
        snapcove_platform
        Qt6::Core
        Qt6::Concurrent
        Qt6::Gui)

snapCoveConfigureTarget(snapcove_plugin_screenshot)
