function(snapCoveConfigureTarget targetName)
    if(MSVC)
        target_compile_options(${targetName} PRIVATE
            /W4
            /permissive-
            /utf-8
            /EHsc
            /bigobj
            /Zc:__cplusplus)
        if(SNAPCOVE_WARNINGS_AS_ERRORS)
            target_compile_options(${targetName} PRIVATE /WX)
        endif()
        target_compile_definitions(${targetName} PRIVATE
            NOMINMAX
            WIN32_LEAN_AND_MEAN
            _CRT_SECURE_NO_WARNINGS)
    else()
        target_compile_options(${targetName} PRIVATE
            -Wall
            -Wextra
            -Wpedantic)
        if(SNAPCOVE_WARNINGS_AS_ERRORS)
            target_compile_options(${targetName} PRIVATE -Werror)
        endif()
    endif()

    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${targetName} PRIVATE -fno-omit-frame-pointer)
    endif()
endfunction()

function(snapCoveAddQtTest targetName)
    cmake_parse_arguments(ARG "" "" "SOURCES;LIBRARIES" ${ARGN})
    qt_add_executable(${targetName} ${ARG_SOURCES})
    snapCoveConfigureTarget(${targetName})
    target_link_libraries(${targetName} PRIVATE
        Qt6::Test
        ${ARG_LIBRARIES})
    set_target_properties(${targetName} PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/tests"
        WIN32_EXECUTABLE OFF)
    target_link_libraries(${targetName} PRIVATE Qt6::Core)
    add_test(NAME ${targetName} COMMAND ${targetName})
    set(_snapCoveTestFontDir "/usr/share/fonts")
    if(WIN32)
        set(_snapCoveTestFontDir "C:/Windows/Fonts")
    elseif(APPLE)
        set(_snapCoveTestFontDir "/System/Library/Fonts")
    endif()
    set(_snapCoveTestEnvironmentModifications
        "QT_QPA_PLATFORM=set:offscreen"
        "QT_QPA_FONTDIR=set:${_snapCoveTestFontDir}")
    if(SNAPCOVE_QT_BIN_DIR)
        list(APPEND _snapCoveTestEnvironmentModifications
             "PATH=path_list_prepend:${SNAPCOVE_QT_BIN_DIR}")
    endif()
    if(SNAPCOVE_OPENCV_BIN_DIR)
        list(APPEND _snapCoveTestEnvironmentModifications
             "PATH=path_list_prepend:${SNAPCOVE_OPENCV_BIN_DIR}")
    endif()
    if(SNAPCOVE_FFMPEG_BIN_DIR)
        list(APPEND _snapCoveTestEnvironmentModifications
             "PATH=path_list_prepend:${SNAPCOVE_FFMPEG_BIN_DIR}")
    endif()
    if(UNIX AND NOT APPLE)
        set(_snapCoveTestLibDirs "")
        if(SNAPCOVE_FFMPEG_ROOT)
            list(APPEND _snapCoveTestLibDirs "${SNAPCOVE_FFMPEG_ROOT}/lib")
        endif()
        if(SNAPCOVE_OPENCV_LIB_DIR)
            list(APPEND _snapCoveTestLibDirs "${SNAPCOVE_OPENCV_LIB_DIR}")
        endif()
        foreach(_snapCoveTestLibDir IN LISTS _snapCoveTestLibDirs)
            list(APPEND _snapCoveTestEnvironmentModifications
                 "LD_LIBRARY_PATH=path_list_prepend:${_snapCoveTestLibDir}")
        endforeach()
    elseif(APPLE)
        set(_snapCoveTestLibDirs "")
        if(SNAPCOVE_FFMPEG_ROOT)
            list(APPEND _snapCoveTestLibDirs "${SNAPCOVE_FFMPEG_ROOT}/lib")
        endif()
        if(SNAPCOVE_OPENCV_LIB_DIR)
            list(APPEND _snapCoveTestLibDirs "${SNAPCOVE_OPENCV_LIB_DIR}")
        endif()
        foreach(_snapCoveTestLibDir IN LISTS _snapCoveTestLibDirs)
            list(APPEND _snapCoveTestEnvironmentModifications
                 "DYLD_LIBRARY_PATH=path_list_prepend:${_snapCoveTestLibDir}")
        endforeach()
        if(SNAPCOVE_QT_BIN_DIR)
            list(APPEND _snapCoveTestEnvironmentModifications
                 "DYLD_FRAMEWORK_PATH=path_list_prepend:${SNAPCOVE_QT_BIN_DIR}")
        endif()
    endif()
    set_tests_properties(${targetName} PROPERTIES
        ENVIRONMENT_MODIFICATION "${_snapCoveTestEnvironmentModifications}")
endfunction()

if(TARGET Qt6::Core)
    get_target_property(_snapCoveQtCoreLocation Qt6::Core IMPORTED_LOCATION_RELEASE)
    if(NOT _snapCoveQtCoreLocation)
        get_target_property(_snapCoveQtCoreLocation Qt6::Core IMPORTED_LOCATION_DEBUG)
    endif()
    if(_snapCoveQtCoreLocation)
        get_filename_component(SNAPCOVE_QT_BIN_DIR "${_snapCoveQtCoreLocation}" DIRECTORY)
    endif()
endif()

if(EXISTS "${SNAPCOVE_THIRD_PARTY_DIR}/ffmpeg/bin")
    set(SNAPCOVE_FFMPEG_BIN_DIR
        "${SNAPCOVE_THIRD_PARTY_DIR}/ffmpeg/bin")
endif()
