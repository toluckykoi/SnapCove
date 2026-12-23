#!/bin/bash

# @Author      ：幸运锦鲤
# @Time        : 2026-12-01
# @version     : bash
# @Update time : 2026-12-21
# @Description : 下载并编译 macOS 第三方依赖 x264 / FFmpeg / OpenCV，支持 arm64 / x86_64 / universal

set -euo pipefail

if [[ "$(uname -s)" != "Darwin" ]]; then
    echo "build-macos-deps.sh 仅用于 macOS。" >&2
    echo "Linux 依赖请执行 scripts/build-linux-deps.sh。" >&2
    exit 1
fi

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
PREFIX="${ROOT}/third_party/macos"
CACHE="${SNAPCOVE_DEPS_CACHE:-${ROOT}/build/deps-src}"
JOBS="$(sysctl -n hw.ncpu 2>/dev/null || echo 4)"

X264_REF="${X264_REF:-stable}"
FFMPEG_VERSION="${FFMPEG_VERSION:-7.1}"
OPENCV_VERSION="${OPENCV_VERSION:-4.14.0}"
DEPLOYMENT_TARGET="${SNAPCOVE_MACOS_DEPLOYMENT_TARGET:-12.0}"

HOST_ARCH="$(uname -m)"
ARCH="$HOST_ARCH"

while [[ $# -gt 0 ]]; do
    case "$1" in
        -h|--help)
            sed -n '3,7p' "${BASH_SOURCE[0]}" | sed 's/^# \{0,1\}//'
            exit 0 ;;
        --arch)
            [[ $# -ge 2 ]] || { echo "--arch 缺少架构参数" >&2; exit 2; }
            ARCH="$2"; shift 2 ;;
        --arch=*) ARCH="${1#--arch=}"; shift ;;
        -j|--jobs)
            [[ $# -ge 2 ]] || { echo "$1 缺少任务数" >&2; exit 2; }
            JOBS="$2"; shift 2 ;;
        --jobs=*) JOBS="${1#--jobs=}"; shift ;;
        --prefix)
            [[ $# -ge 2 ]] || { echo "--prefix 缺少目录" >&2; exit 2; }
            PREFIX="$2"; shift 2 ;;
        --prefix=*) PREFIX="${1#--prefix=}"; shift ;;
        *) echo "未知参数：$1" >&2; exit 2 ;;
    esac
done

case "$ARCH" in
    universal|universal2) ARCH_SLICES=("arm64" "x86_64") ;;
    arm64|aarch64)        ARCH_SLICES=("arm64") ;;
    x86_64|amd64|x64)     ARCH_SLICES=("x86_64") ;;
    *) echo "--arch 只接受 arm64 / x86_64 / universal：$ARCH" >&2; exit 2 ;;
esac

mkdir -p "${PREFIX}" "${CACHE}"
PREFIX="$(cd "${PREFIX}" && pwd)"
CACHE="$(cd "${CACHE}" && pwd)"
SOURCE_ROOT="${ROOT}/third_party/macos"

snapCoveSourceTree() {
    local name="$1" cachedir="$2" url="$3" archive="$4" extractor="$5"
    local bundled="${SOURCE_ROOT}/${name}/src"

    if [[ -d "${bundled}" ]] && [[ -n "$(ls -A "${bundled}" 2>/dev/null)" ]]; then
        echo "==> 使用仓库内源码树 third_party/macos/${name}/src" >&2
        echo "${bundled}"
        return 0
    fi

    if [[ ! -d "${cachedir}" ]]; then
        echo "==> 仓库内缺少 third_party/macos/${name}/src，下载 ${url}" >&2
        curl -fL --retry 3 -o "${archive}.part" "${url}"
        mv "${archive}.part" "${archive}"
        rm -rf "${cachedir}"
        ${extractor} "${archive}" -C "${CACHE}"
    fi
    echo "${cachedir}"
}

needs_nasm() {
    for slice in "${ARCH_SLICES[@]}"; do
        [[ "$slice" == "x86_64" ]] && return 0
    done
    return 1
}

if needs_nasm && ! command -v nasm >/dev/null 2>&1; then
    echo "错误：构建 x86_64 切片需要 nasm。" >&2
    echo "      执行 brew install nasm 后重试。" >&2
    exit 1
fi

echo "==> 目标架构：${ARCH_SLICES[*]}，最低系统版本 ${DEPLOYMENT_TARGET}"
echo "    依赖前缀：${PREFIX}"
echo "    源码缓存：${CACHE}"

X264_SRC="$(snapCoveSourceTree x264 "${CACHE}/x264-${X264_REF}" \
    "https://code.videolan.org/videolan/x264/-/archive/${X264_REF}/x264-${X264_REF}.tar.bz2" \
    "${CACHE}/x264-${X264_REF}.tar.bz2" "tar xjf")"

X264_SLICES=()
for slice in "${ARCH_SLICES[@]}"; do
    X264_PREFIX="${CACHE}/x264-prefix-${slice}"
    X264_SLICES+=("${X264_PREFIX}")
    if [[ -f "${X264_PREFIX}/lib/libx264.a" ]]; then
        echo "==> x264（${slice}）已存在，跳过"
        continue
    fi
    echo "==> 编译 x264（${slice}）"
    X264_BUILD="${CACHE}/x264-build-${slice}"
    rm -rf "${X264_BUILD}"
    cp -R "${X264_SRC}" "${X264_BUILD}"
    (
        cd "${X264_BUILD}"
        ./configure --prefix="${X264_PREFIX}" \
            --enable-static --disable-shared --disable-cli --enable-pic \
            --host="${slice}-apple-darwin" \
            --extra-cflags="-arch ${slice} -mmacosx-version-min=${DEPLOYMENT_TARGET}" \
            --extra-ldflags="-arch ${slice} -mmacosx-version-min=${DEPLOYMENT_TARGET}"
        make -j"${JOBS}"
        make install
    )
done

FFMPEG_SRC="$(snapCoveSourceTree ffmpeg "${CACHE}/ffmpeg-${FFMPEG_VERSION}" \
    "https://ffmpeg.org/releases/ffmpeg-${FFMPEG_VERSION}.tar.xz" \
    "${CACHE}/ffmpeg-${FFMPEG_VERSION}.tar.xz" "tar xJf")"

FFMPEG_SLICE_PREFIXES=()
for slice in "${ARCH_SLICES[@]}"; do
    SLICE_PREFIX="${CACHE}/ffmpeg-prefix-${slice}"
    FFMPEG_SLICE_PREFIXES+=("${SLICE_PREFIX}")
    if [[ -f "${SLICE_PREFIX}/lib/libavcodec.dylib" ]]; then
        echo "==> FFmpeg（${slice}）已存在，跳过"
        continue
    fi
    X264_FOR_SLICE=""
    for candidate in "${X264_SLICES[@]}"; do
        if [[ "$candidate" == *"-${slice}" ]]; then
            X264_FOR_SLICE="$candidate"
            break
        fi
    done
    [[ -n "$X264_FOR_SLICE" ]] || { echo "错误：找不到 ${slice} 切片的 x264 前缀" >&2; exit 1; }

    echo "==> 编译 FFmpeg ${FFMPEG_VERSION}（${slice}）"
    FFMPEG_BUILD="${CACHE}/ffmpeg-build-${slice}"
    rm -rf "${FFMPEG_BUILD}"
    cp -R "${FFMPEG_SRC}" "${FFMPEG_BUILD}"
    (
        cd "${FFMPEG_BUILD}"
        export PKG_CONFIG_PATH="${X264_FOR_SLICE}/lib/pkgconfig"
        ./configure --prefix="${SLICE_PREFIX}" \
            --arch="${slice}" \
            --enable-shared --disable-static --disable-programs --disable-doc --disable-debug \
            --disable-network --disable-autodetect --disable-everything \
            --enable-avcodec --enable-avformat --enable-avutil --enable-avdevice \
            --enable-swscale --enable-swresample --enable-avfilter \
            --enable-videotoolbox \
            --enable-protocol=file,pipe \
            --enable-demuxer=mov,matroska,image2,gif,rawvideo \
            --enable-muxer=mp4,mov,matroska,image2 \
            --enable-encoder=libx264,h264_videotoolbox,aac,pcm_s16le,mjpeg,png \
            --enable-decoder=h264,aac,pcm_s16le,mjpeg,png,gif,rawvideo \
            --enable-parser=h264,aac,mjpeg,png \
            --enable-bsf=h264_mp4toannexb,aac_adtstoasc,extract_extradata \
            --enable-gpl --enable-libx264 \
            --enable-pic \
            --extra-cflags="-arch ${slice} -mmacosx-version-min=${DEPLOYMENT_TARGET} -I${X264_FOR_SLICE}/include" \
            --extra-ldflags="-arch ${slice} -mmacosx-version-min=${DEPLOYMENT_TARGET} -L${X264_FOR_SLICE}/lib"
        make -j"${JOBS}"
        make install
    )
done

FFMPEG_PREFIX="${PREFIX}/ffmpeg"
if [[ ${#FFMPEG_SLICE_PREFIXES[@]} -eq 1 ]]; then
    echo "==> 安装 FFmpeg 到 ${FFMPEG_PREFIX}"
    rm -rf "${FFMPEG_PREFIX}/include" "${FFMPEG_PREFIX}/lib"
    mkdir -p "${FFMPEG_PREFIX}"
    cp -R "${FFMPEG_SLICE_PREFIXES[0]}/include" "${FFMPEG_PREFIX}/include"
    cp -R "${FFMPEG_SLICE_PREFIXES[0]}/lib" "${FFMPEG_PREFIX}/lib"
else
    echo "==> lipo 合并 FFmpeg 为通用二进制"
    rm -rf "${FFMPEG_PREFIX}/include" "${FFMPEG_PREFIX}/lib"
    mkdir -p "${FFMPEG_PREFIX}/lib"
    cp -R "${FFMPEG_SLICE_PREFIXES[0]}/include" "${FFMPEG_PREFIX}/include"
    for lib in "${FFMPEG_SLICE_PREFIXES[0]}"/lib/*.dylib; do
        name="$(basename "$lib")"
        lipo -create \
            "${FFMPEG_SLICE_PREFIXES[0]}/lib/${name}" \
            "${FFMPEG_SLICE_PREFIXES[1]}/lib/${name}" \
            -output "${FFMPEG_PREFIX}/lib/${name}"
    done
    for link in "${FFMPEG_SLICE_PREFIXES[0]}"/lib/*.dylib; do
        name="$(basename "$link")"
        if [[ ! -e "${FFMPEG_PREFIX}/lib/${name}" ]]; then
            target="$(readlink "$link" || true)"
            if [[ -n "$target" ]]; then
                ln -sf "$target" "${FFMPEG_PREFIX}/lib/${name}"
            fi
        fi
    done
    if [[ -d "${FFMPEG_SLICE_PREFIXES[0]}/lib/pkgconfig" ]]; then
        cp -R "${FFMPEG_SLICE_PREFIXES[0]}/lib/pkgconfig" "${FFMPEG_PREFIX}/lib/pkgconfig"
    fi
fi
install -m 0644 "${FFMPEG_SRC}/COPYING.GPLv2" "${FFMPEG_PREFIX}/COPYING.GPLv2"
install -m 0644 "${FFMPEG_SRC}/COPYING.LGPLv2.1" "${FFMPEG_PREFIX}/COPYING.LGPLv2.1"
install -m 0644 "${X264_SRC}/COPYING" "${FFMPEG_PREFIX}/COPYING.x264"

OPENCV_SRC="$(snapCoveSourceTree opencv "${CACHE}/opencv-${OPENCV_VERSION}" \
    "https://github.com/opencv/opencv/archive/refs/tags/${OPENCV_VERSION}.tar.gz" \
    "${CACHE}/opencv-${OPENCV_VERSION}.tar.gz" "tar xzf")"
OPENCV_BUILD="${CACHE}/opencv-build-${OPENCV_VERSION}-${ARCH}"
OPENCV_PREFIX="${PREFIX}/opencv"
if [[ ! -f "${OPENCV_PREFIX}/lib/cmake/opencv4/OpenCVConfig.cmake" ]]; then
    echo "==> 编译 OpenCV ${OPENCV_VERSION}（${ARCH_SLICES[*]}）"
    rm -rf "${OPENCV_BUILD}"
    cmake -S "${OPENCV_SRC}" -B "${OPENCV_BUILD}" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release \
        -DCMAKE_INSTALL_PREFIX="${OPENCV_PREFIX}" \
        -DCMAKE_OSX_ARCHITECTURES="$(IFS=';'; echo "${ARCH_SLICES[*]}")" \
        -DCMAKE_OSX_DEPLOYMENT_TARGET="${DEPLOYMENT_TARGET}" \
        -DCMAKE_INSTALL_RPATH='@loader_path' \
        -DCMAKE_BUILD_WITH_INSTALL_RPATH=OFF \
        -DBUILD_LIST=core,imgproc \
        -DBUILD_SHARED_LIBS=ON \
        -DBUILD_opencv_world=OFF \
        -DBUILD_TESTS=OFF -DBUILD_PERF_TESTS=OFF -DBUILD_EXAMPLES=OFF -DBUILD_opencv_apps=OFF \
        -DBUILD_JAVA=OFF -DBUILD_opencv_python2=OFF -DBUILD_opencv_python3=OFF \
        -DWITH_IPP=OFF -DWITH_OPENCL=OFF -DWITH_TBB=OFF -DWITH_OPENMP=OFF \
        -DWITH_FFMPEG=OFF -DWITH_GSTREAMER=OFF -DWITH_AVFOUNDATION=OFF -DWITH_QUICKTIME=OFF \
        -DWITH_JPEG=OFF -DWITH_PNG=OFF -DWITH_TIFF=OFF -DWITH_WEBP=OFF -DWITH_OPENEXR=OFF \
        -DWITH_EIGEN=OFF -DWITH_LAPACK=OFF -DWITH_PROTOBUF=OFF -DWITH_1394=OFF \
        -DWITH_OPENNI=OFF -DWITH_OPENNI2=OFF -DWITH_GDAL=OFF -DWITH_GDCM=OFF \
        -DCV_TRACE=OFF -DOPENCV_ENABLE_NONFREE=OFF -DOPENCV_GENERATE_PKGCONFIG=ON
    cmake --build "${OPENCV_BUILD}" -j"${JOBS}"
    cmake --install "${OPENCV_BUILD}"
    install -m 0644 "${OPENCV_SRC}/LICENSE" "${OPENCV_PREFIX}/LICENSE"
fi

cat > "${PREFIX}/BUILD-INFO.txt" <<EOF
SnapCove macOS third-party build
Architectures:  ${ARCH_SLICES[*]} (deployment target ${DEPLOYMENT_TARGET})
x264:           ${X264_REF} (static, linked into libavcodec)
FFmpeg:         ${FFMPEG_VERSION} (shared, GPL, bundled static x264, VideoToolbox enabled)
OpenCV:         ${OPENCV_VERSION} (shared, modules: core imgproc)
Built:          $(date -u +%Y-%m-%dT%H:%M:%SZ)
EOF

echo "完成：${PREFIX}"
