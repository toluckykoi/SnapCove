if(NOT WIN32)
    find_package(Qt6 REQUIRED COMPONENTS Widgets)
    add_executable(snapcove_longshot_target SnapCoveLongShotTargetQt.cpp)
    set_target_properties(snapcove_longshot_target PROPERTIES
        OUTPUT_NAME "SnapCoveLongShotTarget"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    target_link_libraries(snapcove_longshot_target PRIVATE Qt6::Widgets)
    snapCoveConfigureTarget(snapcove_longshot_target)
    return()
endif()

add_executable(snapcove_longshot_target
    SnapCoveLongShotTarget.cpp)

set_target_properties(snapcove_longshot_target PROPERTIES
    OUTPUT_NAME "SnapCoveLongShotTarget"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin"
    WIN32_EXECUTABLE ON)

target_compile_definitions(snapcove_longshot_target PRIVATE
    NOMINMAX
    WIN32_LEAN_AND_MEAN
    UNICODE
    _UNICODE)
target_link_libraries(snapcove_longshot_target PRIVATE user32 gdi32 shell32)

snapCoveConfigureTarget(snapcove_longshot_target)
