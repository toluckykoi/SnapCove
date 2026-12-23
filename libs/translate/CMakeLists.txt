add_library(snapcove_translate STATIC
    include/snapcove/SnapCoveTranslateTypes.h
    include/snapcove/SnapCoveTranslateService.h
    src/SnapCoveTranslateTypes.cpp
    src/SnapCoveTranslateService.cpp)

target_include_directories(snapcove_translate
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_translate
    PUBLIC
        snapcove_api
        Qt6::Core
        Qt6::Gui
        Qt6::Network)

snapCoveConfigureTarget(snapcove_translate)
