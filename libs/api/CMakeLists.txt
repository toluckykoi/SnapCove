add_library(snapcove_api STATIC
    src/SnapCoveApplicationMode.cpp
    src/SnapCoveAnnotationTypes.cpp
    src/SnapCoveAnnotationItem.cpp
    src/SnapCoveFileNaming.cpp
    src/SnapCoveOutputSettings.cpp)

target_include_directories(snapcove_api
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<BUILD_INTERFACE:${CMAKE_BINARY_DIR}/generated>)

target_link_libraries(snapcove_api
    PUBLIC
        Qt6::Core
        Qt6::Gui
        Qt6::Widgets)

target_compile_features(snapcove_api PUBLIC cxx_std_20)

snapCoveConfigureTarget(snapcove_api)
