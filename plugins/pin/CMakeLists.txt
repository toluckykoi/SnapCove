add_library(snapcove_plugin_pin STATIC
    include/snapcove/SnapCovePinPlugin.h
    include/snapcove/SnapCovePinStore.h
    include/snapcove/SnapCovePinWindow.h
    src/SnapCovePinPlugin.cpp
    src/SnapCovePinStore.cpp
    src/SnapCovePinWindow.cpp)

target_include_directories(snapcove_plugin_pin
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_plugin_pin
    PUBLIC
        snapcove_api
        snapcove_core
        snapcove_ocr
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Concurrent
        Qt6::PrintSupport)

snapCoveConfigureTarget(snapcove_plugin_pin)
