if(NOT DEFINED SNAPCOVE_BUNDLE)
    message(FATAL_ERROR "SNAPCOVE_BUNDLE 未定义")
endif()
if(NOT EXISTS "${SNAPCOVE_BUNDLE}")
    message(FATAL_ERROR "找不到 bundle：${SNAPCOVE_BUNDLE}")
endif()

set(_snapCoveFrameworks "${SNAPCOVE_BUNDLE}/Contents/Frameworks")
file(MAKE_DIRECTORY "${_snapCoveFrameworks}")

set(_snapCoveLibs "")
foreach(_snapCoveDir IN ITEMS "${SNAPCOVE_FFMPEG_LIB_DIR}" "${SNAPCOVE_OPENCV_LIB_DIR}")
    if(NOT _snapCoveDir)
        continue()
    endif()
    if(NOT IS_DIRECTORY "${_snapCoveDir}")
        message(WARNING "SnapCove: 依赖目录不存在，跳过：${_snapCoveDir}")
        continue()
    endif()
    file(GLOB _snapCoveCandidates
        "${_snapCoveDir}/libavcodec*.dylib"
        "${_snapCoveDir}/libavformat*.dylib"
        "${_snapCoveDir}/libavutil*.dylib"
        "${_snapCoveDir}/libswscale*.dylib"
        "${_snapCoveDir}/libswresample*.dylib"
        "${_snapCoveDir}/libavfilter*.dylib"
        "${_snapCoveDir}/libavdevice*.dylib"
        "${_snapCoveDir}/libopencv_*.dylib")
    foreach(_snapCoveLib IN LISTS _snapCoveCandidates)
        get_filename_component(_snapCoveReal "${_snapCoveLib}" REALPATH)
        if(NOT _snapCoveReal STREQUAL _snapCoveLib)
            continue()
        endif()
        list(APPEND _snapCoveLibs "${_snapCoveLib}")
    endforeach()
endforeach()

if(NOT _snapCoveLibs)
    message(STATUS "SnapCove: 没有需要打包的 dylib（可能是静态链接或依赖缺失）")
    return()
endif()

list(REMOVE_DUPLICATES _snapCoveLibs)

function(snapCoveDylibInstallName dylibPath resultVar)
    execute_process(
        COMMAND otool -D "${dylibPath}"
        OUTPUT_VARIABLE _snapCoveIdOutput
        RESULT_VARIABLE _snapCoveIdResult
        ERROR_QUIET)
    string(REPLACE "\r" "" _snapCoveIdOutput "${_snapCoveIdOutput}")
    string(REPLACE "\n" ";" _snapCoveIdLines "${_snapCoveIdOutput}")
    set(_snapCoveId "")
    foreach(_snapCoveLine IN LISTS _snapCoveIdLines)
        string(STRIP "${_snapCoveLine}" _snapCoveLine)
        if(_snapCoveLine AND NOT _snapCoveLine MATCHES ":$")
            set(_snapCoveId "${_snapCoveLine}")
        endif()
    endforeach()
    if(NOT _snapCoveId)
        set(_snapCoveId "${dylibPath}")
    endif()
    set(${resultVar} "${_snapCoveId}" PARENT_SCOPE)
endfunction()

set(_snapCoveOldIds "")
set(_snapCoveRpathNames "")
foreach(_snapCoveLib IN LISTS _snapCoveLibs)
    snapCoveDylibInstallName("${_snapCoveLib}" _snapCoveOldId)
    get_filename_component(_snapCoveRpathName "${_snapCoveOldId}" NAME)
    if(NOT _snapCoveRpathName)
        get_filename_component(_snapCoveRpathName "${_snapCoveLib}" NAME)
    endif()
    list(APPEND _snapCoveOldIds "${_snapCoveOldId}")
    list(APPEND _snapCoveRpathNames "${_snapCoveRpathName}")
endforeach()

set(_snapCoveBundledNames "")
foreach(_snapCoveLib IN LISTS _snapCoveLibs)
    get_filename_component(_snapCoveName "${_snapCoveLib}" NAME)
    list(APPEND _snapCoveBundledNames "${_snapCoveName}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -E copy_if_different
                "${_snapCoveLib}" "${_snapCoveFrameworks}/${_snapCoveName}"
        RESULT_VARIABLE _snapCoveCopyResult)
    if(NOT _snapCoveCopyResult EQUAL 0)
        message(FATAL_ERROR "复制 ${_snapCoveName} 到 Frameworks 失败")
    endif()
endforeach()

set(_snapCoveExe "${SNAPCOVE_BUNDLE}/Contents/MacOS/SnapCove")
if(EXISTS "${_snapCoveExe}")
    execute_process(
        COMMAND install_name_tool -add_rpath "@executable_path/../Frameworks"
                "${_snapCoveExe}"
        ERROR_QUIET OUTPUT_QUIET)
    set(_snapCoveIndex 0)
    foreach(_snapCoveOldId IN LISTS _snapCoveOldIds)
        list(GET _snapCoveRpathNames ${_snapCoveIndex} _snapCoveRpathName)
        math(EXPR _snapCoveIndex "${_snapCoveIndex} + 1")
        if(_snapCoveOldId STREQUAL "@rpath/${_snapCoveRpathName}")
            continue()
        endif()
        execute_process(
            COMMAND install_name_tool -change
                    "${_snapCoveOldId}" "@rpath/${_snapCoveRpathName}"
                    "${_snapCoveExe}"
            ERROR_QUIET OUTPUT_QUIET)
    endforeach()
endif()

set(_snapCoveIndex 0)
foreach(_snapCoveLib IN LISTS _snapCoveLibs)
    list(GET _snapCoveOldIds ${_snapCoveIndex} _snapCoveOldId)
    list(GET _snapCoveRpathNames ${_snapCoveIndex} _snapCoveRpathName)
    math(EXPR _snapCoveIndex "${_snapCoveIndex} + 1")
    get_filename_component(_snapCoveName "${_snapCoveLib}" NAME)
    set(_snapCoveBundled "${_snapCoveFrameworks}/${_snapCoveName}")
    execute_process(
        COMMAND install_name_tool -id "@rpath/${_snapCoveRpathName}"
                "${_snapCoveBundled}"
        ERROR_QUIET OUTPUT_QUIET)
    execute_process(
        COMMAND install_name_tool -add_rpath "@loader_path"
                "${_snapCoveBundled}"
        ERROR_QUIET OUTPUT_QUIET)
    set(_snapCoveDepIndex 0)
    foreach(_snapCoveDepId IN LISTS _snapCoveOldIds)
        list(GET _snapCoveRpathNames ${_snapCoveDepIndex} _snapCoveDepRpathName)
        math(EXPR _snapCoveDepIndex "${_snapCoveDepIndex} + 1")
        if(_snapCoveDepId STREQUAL "@rpath/${_snapCoveDepRpathName}")
            continue()
        endif()
        execute_process(
            COMMAND install_name_tool -change
                    "${_snapCoveDepId}" "@rpath/${_snapCoveDepRpathName}"
                    "${_snapCoveBundled}"
            ERROR_QUIET OUTPUT_QUIET)
    endforeach()
endforeach()

foreach(_snapCoveDir IN ITEMS "${SNAPCOVE_FFMPEG_LIB_DIR}" "${SNAPCOVE_OPENCV_LIB_DIR}")
    if(NOT _snapCoveDir OR NOT IS_DIRECTORY "${_snapCoveDir}")
        continue()
    endif()
    file(GLOB _snapCoveLinks "${_snapCoveDir}/libav*.dylib" "${_snapCoveDir}/libsw*.dylib"
        "${_snapCoveDir}/libopencv_*.dylib")
    foreach(_snapCoveLink IN LISTS _snapCoveLinks)
        get_filename_component(_snapCoveReal "${_snapCoveLink}" REALPATH)
        if(_snapCoveReal STREQUAL _snapCoveLink)
            continue()
        endif()
        get_filename_component(_snapCoveLinkName "${_snapCoveLink}" NAME)
        get_filename_component(_snapCoveRealName "${_snapCoveReal}" NAME)
        set(_snapCoveTarget "${_snapCoveFrameworks}/${_snapCoveLinkName}")
        if(NOT EXISTS "${_snapCoveTarget}")
            execute_process(
                COMMAND "${CMAKE_COMMAND}" -E create_symlink
                        "${_snapCoveRealName}" "${_snapCoveTarget}"
                RESULT_VARIABLE _snapCoveLinkResult)
            if(NOT _snapCoveLinkResult EQUAL 0)
                message(WARNING "创建软链接 ${_snapCoveLinkName} 失败")
            endif()
        endif()
    endforeach()
endforeach()

if(NOT DEFINED SNAPCOVE_BUNDLE_IDENTIFIER OR NOT SNAPCOVE_BUNDLE_IDENTIFIER)
    set(SNAPCOVE_BUNDLE_IDENTIFIER "com.snapcove.app")
endif()

execute_process(
    COMMAND codesign --force --deep --sign -
            --identifier "${SNAPCOVE_BUNDLE_IDENTIFIER}"
            "-r=designated => identifier \"${SNAPCOVE_BUNDLE_IDENTIFIER}\""
            "${SNAPCOVE_BUNDLE}"
    RESULT_VARIABLE _snapCoveSignResult
    ERROR_VARIABLE _snapCoveSignError
    OUTPUT_QUIET)
if(NOT _snapCoveSignResult EQUAL 0)
    message(WARNING "SnapCove: ad-hoc 签名失败: ${_snapCoveSignError}")
endif()

message(STATUS "SnapCove: 已把 ${_snapCoveBundledNames} 打包进 ${_snapCoveFrameworks}")
