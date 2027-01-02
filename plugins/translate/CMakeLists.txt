add_library(snapcove_plugin_translate STATIC
    include/snapcove/SnapCoveTranslateHost.h
    include/snapcove/SnapCoveTranslatePlugin.h
    include/snapcove/SnapCoveTranslateWindow.h
    include/snapcove/SnapCoveTranslateWindowPlacement.h
    src/SnapCoveTranslateHost.cpp
    src/SnapCoveTranslatePlugin.cpp
    src/SnapCoveTranslateWindow.cpp
    src/SnapCoveTranslateWindowPlacement.cpp)

target_include_directories(snapcove_plugin_translate
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_plugin_translate
    PUBLIC
        snapcove_api
        snapcove_core
        snapcove_ocr
        snapcove_platform
        snapcove_translate
        snapcove_ui
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets
        Qt6::Network)

snapCoveConfigureTarget(snapcove_plugin_translate)
