#!/usr/bin/env bash

# @Author      ：幸运锦鲤
# @Time        : 2026-11-30
# @version     : bash
# @Update time : 2026-12-21
# @Description : 下载并编译 Linux 第三方依赖 nasm / x264 / FFmpeg / OpenCV 到 third_party/linux

set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PREFIX="${1:-${ROOT}/third_party/linux}"
CACHE="${SNAPCOVE_DEPS_CACHE:-${ROOT}/build/deps-src}"
JOBS="${JOBS:-$(nproc)}"

X264_REF="${X264_REF:-stable}"
FFMPEG_VERSION="${FFMPEG_VERSION:-7.1}"
OPENCV_VERSION="${OPENCV_VERSION:-4.14.0}"

mkdir -p "${PREFIX}" "${CACHE}"
PREFIX="$(cd "${PREFIX}" && pwd)"
CACHE="$(cd "${CACHE}" && pwd)"

fetch() {
    local url="$1" dest="$2"
    if [[ ! -f "${dest}" ]]; then
        echo "下载 ${url}"
        curl -fL --retry 3 -o "${dest}.part" "${url}"
        mv "${dest}.part" "${dest}"
    fi
}

case "$(uname -m)" in
    aarch64|arm64)
        # arm64 使用 gas 汇编，x264/FFmpeg 不依赖 nasm；无需编译 nasm。
        echo "==> 当前为 $(uname -m)，跳过 nasm（arm64 使用 gas 汇编）"
        ;;
    *)
        NASM_VERSION="${NASM_VERSION:-2.16.03}"
        NASM_PREFIX="${CACHE}/nasm-${NASM_VERSION}"
        if [[ ! -x "${NASM_PREFIX}/bin/nasm" ]] && ! command -v nasm >/dev/null 2>&1; then
            fetch "https://www.nasm.us/pub/nasm/releasebuilds/${NASM_VERSION}/nasm-${NASM_VERSION}.tar.xz" \
                  "${CACHE}/nasm-${NASM_VERSION}.tar.xz"
            rm -rf "${CACHE}/nasm-${NASM_VERSION}"
            tar xJf "${CACHE}/nasm-${NASM_VERSION}.tar.xz" -C "${CACHE}"
            (
                cd "${CACHE}/nasm-${NASM_VERSION}"
                ./configure --prefix="${NASM_PREFIX}"
                make -j"${JOBS}"
                make install
            )
        fi
        if [[ -x "${NASM_PREFIX}/bin/nasm" ]]; then
            export PATH="${NASM_PREFIX}/bin:${PATH}"
        fi
        command -v nasm >/dev/null 2>&1 || {
            echo "错误：未找到 nasm，无法启用 x264/FFmpeg 汇编优化" >&2
            exit 1
        }
        ;;
esac

X264_SRC="${CACHE}/x264-${X264_REF}"
X264_PREFIX="${CACHE}/x264-prefix"
if [[ ! -f "${X264_PREFIX}/lib/libx264.a" || ! -f "${X264_PREFIX}/.asm" ]]; then
    fetch "https://code.videolan.org/videolan/x264/-/archive/${X264_REF}/x264-${X264_REF}.tar.bz2" \
          "${CACHE}/x264-${X264_REF}.tar.bz2"
    rm -rf "${X264_SRC}"
    tar xjf "${CACHE}/x264-${X264_REF}.tar.bz2" -C "${CACHE}"
    (
        cd "${X264_SRC}"
        ./configure --prefix="${X264_PREFIX}" --enable-static --disable-shared \
            --disable-cli --enable-pic
        make -j"${JOBS}"
        make install
    )
    touch "${X264_PREFIX}/.asm"
fi

FFMPEG_SRC="${CACHE}/ffmpeg-${FFMPEG_VERSION}"
FFMPEG_PREFIX="${PREFIX}/ffmpeg"
if [[ ! -f "${FFMPEG_PREFIX}/lib/libavcodec.so" ]]; then
    fetch "https://ffmpeg.org/releases/ffmpeg-${FFMPEG_VERSION}.tar.xz" \
          "${CACHE}/ffmpeg-${FFMPEG_VERSION}.tar.xz"
    rm -rf "${FFMPEG_SRC}"
    tar xJf "${CACHE}/ffmpeg-${FFMPEG_VERSION}.tar.xz" -C "${CACHE}"
    (
        cd "${FFMPEG_SRC}"
        export PKG_CONFIG_PATH="${X264_PREFIX}/lib/pkgconfig"
        ./configure --prefix="${FFMPEG_PREFIX}" \
            --enable-shared --disable-static --disable-programs --disable-doc --disable-debug \
            --disable-network --disable-autodetect --disable-everything \
            --enable-avcodec --enable-avformat --enable-avutil \
            --enable-swscale --enable-swresample --enable-avfilter \
            --enable-protocol=file,pipe \
            --enable-demuxer=mov,matroska,image2,gif,rawvideo \
            --enable-muxer=mp4,mov,matroska,image2 \
            --enable-encoder=libx264,aac,pcm_s16le,mjpeg,png \
            --enable-decoder=h264,aac,pcm_s16le,mjpeg,png,gif,rawvideo \
            --enable-parser=h264,aac,mjpeg,png \
            --enable-bsf=h264_mp4toannexb,aac_adtstoasc,extract_extradata \
            --enable-gpl --enable-libx264 \
            --enable-pic \
            --extra-cflags="-I${X264_PREFIX}/include" \
            --extra-ldflags="-L${X264_PREFIX}/lib"
        make -j"${JOBS}"
        make install
    )
    install -m 0644 "${FFMPEG_SRC}/COPYING.GPLv2" "${FFMPEG_PREFIX}/COPYING.GPLv2"
    install -m 0644 "${FFMPEG_SRC}/COPYING.LGPLv2.1" "${FFMPEG_PREFIX}/COPYING.LGPLv2.1"
    install -m 0644 "${X264_SRC}/COPYING" "${FFMPEG_PREFIX}/COPYING.x264"
fi

OPENCV_SRC="${CACHE}/opencv-${OPENCV_VERSION}"
OPENCV_BUILD="${CACHE}/opencv-build-${OPENCV_VERSION}"
OPENCV_PREFIX="${PREFIX}/opencv"
if [[ ! -f "${OPENCV_PREFIX}/lib/cmake/opencv4/OpenCVConfig.cmake" ]]; then
    fetch "https://github.com/opencv/opencv/archive/refs/tags/${OPENCV_VERSION}.tar.gz" \
          "${CACHE}/opencv-${OPENCV_VERSION}.tar.gz"
    rm -rf "${OPENCV_SRC}" "${OPENCV_BUILD}"
    tar xzf "${CACHE}/opencv-${OPENCV_VERSION}.tar.gz" -C "${CACHE}"
    cmake -S "${OPENCV_SRC}" -B "${OPENCV_BUILD}" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="${OPENCV_PREFIX}" \
        -DCMAKE_INSTALL_RPATH='$ORIGIN' \
        -DCMAKE_BUILD_WITH_INSTALL_RPATH=OFF \
        -DBUILD_LIST=core,imgproc \
        -DBUILD_SHARED_LIBS=ON \
        -DBUILD_opencv_world=OFF \
        -DBUILD_TESTS=OFF -DBUILD_PERF_TESTS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_opencv_apps=OFF \
        -DBUILD_JAVA=OFF -DBUILD_opencv_python2=OFF -DBUILD_opencv_python3=OFF \
        -DWITH_IPP=OFF -DWITH_OPENCL=OFF -DWITH_TBB=OFF -DWITH_OPENMP=OFF \
        -DWITH_FFMPEG=OFF -DWITH_GSTREAMER=OFF -DWITH_V4L=OFF -DWITH_GTK=OFF -DWITH_QT=OFF \
        -DWITH_JPEG=OFF -DWITH_PNG=OFF -DWITH_TIFF=OFF -DWITH_WEBP=OFF -DWITH_OPENEXR=OFF \
        -DWITH_EIGEN=OFF -DWITH_LAPACK=OFF -DWITH_PROTOBUF=OFF -DWITH_1394=OFF \
        -DCV_TRACE=OFF -DOPENCV_ENABLE_NONFREE=OFF -DOPENCV_GENERATE_PKGCONFIG=ON
    cmake --build "${OPENCV_BUILD}" -j"${JOBS}"
    cmake --install "${OPENCV_BUILD}"
    install -m 0644 "${OPENCV_SRC}/LICENSE" "${OPENCV_PREFIX}/LICENSE"
fi

cat > "${PREFIX}/BUILD-INFO.txt" <<EOF
SnapCove Linux third-party build
x264:   ${X264_REF} (0.165.x, static, asm enabled)
FFmpeg: ${FFMPEG_VERSION} (shared, GPL, bundled static x264)
OpenCV: ${OPENCV_VERSION} (shared, modules: core imgproc)
Built:  $(date -u +%Y-%m-%dT%H:%M:%SZ)
EOF

echo "完成：${PREFIX}"
