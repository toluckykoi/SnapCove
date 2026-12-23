add_library(snapcove_record STATIC
    include/snapcove/SnapCoveFrameStore.h
    include/snapcove/SnapCoveIntermediateTrack.h
    include/snapcove/SnapCoveEventTrack.h
    include/snapcove/SnapCoveAudioSegmentWriter.h
    include/snapcove/SnapCoveMultiTrackRecorder.h
    include/snapcove/SnapCoveRecordEffects.h
    include/snapcove/SnapCoveGifExporter.h
    include/snapcove/SnapCoveVideoExporter.h
    src/SnapCoveFrameStore.cpp
    src/SnapCoveIntermediateTrack.cpp
    src/SnapCoveEventTrack.cpp
    src/SnapCoveAudioSegmentWriter.cpp
    src/SnapCoveMultiTrackRecorder.cpp
    src/SnapCoveRecordEffects.cpp
    src/SnapCoveGifExporter.cpp
    src/SnapCoveVideoExporter.cpp
    src/SnapCoveVideoEncoderProbe.cpp
    src/SnapCoveVideoProbe.cpp
    src/SnapCoveVideoEncoderProbe.h)

target_include_directories(snapcove_record
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>)

target_link_libraries(snapcove_record
    PUBLIC
        snapcove_api
        snapcove_platform
        Qt6::Core
        Qt6::Gui)

if(WIN32)
    target_link_libraries(snapcove_record PRIVATE
        mfplat
        mfreadwrite
        mfuuid
        user32
        winmm)
elseif(UNIX AND NOT APPLE)
    find_package(X11 REQUIRED)
    target_link_libraries(snapcove_record PRIVATE X11::X11)
endif()

set(SNAPCOVE_FFMPEG_ROOT "${SNAPCOVE_THIRD_PARTY_DIR}/ffmpeg"
    CACHE PATH "当前平台预编译 FFmpeg 根目录(含 include/lib)")

if(NOT EXISTS "${SNAPCOVE_FFMPEG_ROOT}/include/libavcodec/avcodec.h")
    if(APPLE)
        message(FATAL_ERROR
            "SnapCove: 在 ${SNAPCOVE_FFMPEG_ROOT} 未找到 FFmpeg 头文件。"
            "请先在 macOS 本机执行 scripts/build-macos-deps.sh --arch universal"
            "（源码树已在 third_party/macos/ffmpeg/src，不会联网下载）；"
            "不要依赖 Homebrew 或系统 FFmpeg，旧缓存请删除 CMakeCache.txt 后重新配置。")
    else()
        message(FATAL_ERROR
            "SnapCove: 在 ${SNAPCOVE_FFMPEG_ROOT} 未找到当前平台的 FFmpeg 头文件。"
            "请按平台放入 third_party/<platform>/ffmpeg（include/lib），"
            "不要依赖系统 FFmpeg；旧缓存请删除 CMakeCache.txt 后重新配置。")
    endif()
endif()

set(SNAPCOVE_FFMPEG_FOUND ON)
set(SNAPCOVE_FFMPEG_INCLUDE_DIR "${SNAPCOVE_FFMPEG_ROOT}/include")
foreach(_snapcove_ff_lib avcodec avformat avutil swscale swresample avfilter avdevice)
    if(SNAPCOVE_FFMPEG_${_snapcove_ff_lib}_LIBRARY
       AND NOT "${SNAPCOVE_FFMPEG_${_snapcove_ff_lib}_LIBRARY}"
               MATCHES "^${SNAPCOVE_FFMPEG_ROOT}/")
        unset(SNAPCOVE_FFMPEG_${_snapcove_ff_lib}_LIBRARY CACHE)
    endif()
    find_library(SNAPCOVE_FFMPEG_${_snapcove_ff_lib}_LIBRARY ${_snapcove_ff_lib}
        HINTS "${SNAPCOVE_FFMPEG_ROOT}/lib"
        NO_DEFAULT_PATH
        REQUIRED)
    list(APPEND SNAPCOVE_FFMPEG_LIBRARIES
        ${SNAPCOVE_FFMPEG_${_snapcove_ff_lib}_LIBRARY})
endforeach()

if(SNAPCOVE_FFMPEG_FOUND)
    target_link_libraries(snapcove_record PRIVATE ${SNAPCOVE_FFMPEG_LIBRARIES})
    target_include_directories(snapcove_record PRIVATE
        ${SNAPCOVE_FFMPEG_INCLUDE_DIR})
    target_compile_definitions(snapcove_record PRIVATE SNAPCOVE_HAVE_FFMPEG=1)
endif()

snapCoveConfigureTarget(snapcove_record)
