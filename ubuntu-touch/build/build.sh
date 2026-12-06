#!/bin/bash
# Cross-build the game for Ubuntu Touch (arm64) and stage it: the stripped program plus the
# shared libraries it needs that a phone does not have (SDL3, OpenAL Soft, FFmpeg).
#
# Once before:  sudo ./setup-host.sh;  ./build-host-shaderc.sh;  ./build-ffmpeg-aarch64.sh
#
# Environment (all optional):
#   GGC_GAME          generals (the base game, default) or zerohour
#   GGC_WORK          work directory              (default ~/.cache/generals-ut)
#   GGC_BUILD_DIR     CMake build directory       (default $GGC_WORK/build-aarch64, for Zero Hour build-aarch64-zh)
#   GGC_STAGE_DIR     output                      (default $GGC_WORK/stage, for Zero Hour stage-zh)
#   GGC_FFMPEG_PREFIX FFmpeg from build-ffmpeg-aarch64.sh (default $GGC_WORK/ffmpeg-aarch64)
#   GGC_HOST_SHADERC  shaderc from build-host-shaderc.sh  (default $GGC_WORK/host-tools/cmake/bgfx/shaderc)
#   GGC_JOBS          parallel jobs               (default: number of CPUs)
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "$HERE/../.." && pwd)
WORK=${GGC_WORK:-$HOME/.cache/generals-ut}
case "${GGC_GAME:-generals}" in
  generals) TARGET=g_generals; EXE=Generals/generalsv;    GAME_FLAGS="-DRTS_BUILD_GENERALS=ON -DRTS_BUILD_ZEROHOUR=OFF"; SUFFIX="" ;;
  zerohour) TARGET=z_generals; EXE=GeneralsMD/generalszh; GAME_FLAGS="-DRTS_BUILD_GENERALS=OFF -DRTS_BUILD_ZEROHOUR=ON"; SUFFIX="-zh" ;;
  *) echo "GGC_GAME must be generals or zerohour"; exit 1 ;;
esac
BLD=${GGC_BUILD_DIR:-$WORK/build-aarch64$SUFFIX}
STAGE=${GGC_STAGE_DIR:-$WORK/stage$SUFFIX}
FFMPEG=${GGC_FFMPEG_PREFIX:-$WORK/ffmpeg-aarch64}
SHADERC=${GGC_HOST_SHADERC:-$WORK/host-tools/cmake/bgfx/shaderc}
PROGRAM=$(basename "$EXE")

[ -x "$SHADERC" ] || { echo "host shaderc not found at $SHADERC: run build-host-shaderc.sh first"; exit 1; }
[ -f "$FFMPEG/lib/pkgconfig/libavcodec.pc" ] || { echo "FFmpeg not found in $FFMPEG: run build-ffmpeg-aarch64.sh first"; exit 1; }

export PKG_CONFIG_PATH="$FFMPEG/lib/pkgconfig"
if [ ! -f "$BLD/build.ninja" ]; then
  cmake -S "$SRC" -B "$BLD" -G Ninja \
    -DCMAKE_TOOLCHAIN_FILE="$HERE/aarch64-toolchain.cmake" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$FFMPEG" \
    $GAME_FLAGS \
    -DRTS_BUILD_GENERALS_TOOLS=OFF -DRTS_BUILD_ZEROHOUR_TOOLS=OFF -DRTS_BUILD_CORE_TOOLS=OFF \
    -DRTS_BUILD_OPTION_FFMPEG=ON \
    -DRTS_CRASHDUMP_ENABLE=OFF -DRTS_GAMEMEMORY_ENABLE=OFF \
    -DSAGE_USE_SDL3=ON -DSAGE_USE_OPENAL=ON \
    -DGGC_RENDER_BACKEND=bgfx -DGGC_BGFX_RENDERER=gles \
    -DGGC_HOST_SHADERC="$SHADERC" \
    -DSDL_X11=OFF -DSDL_WAYLAND=ON -DSDL_KMSDRM=OFF -DSDL_VULKAN=OFF -DSDL_OPENGL=OFF -DSDL_OPENGLES=ON \
    -DSDL_PULSEAUDIO=ON -DSDL_PIPEWIRE=ON -DSDL_ALSA=ON -DSDL_JACK=OFF -DSDL_SNDIO=OFF \
    -DBGFX_WITH_WAYLAND=ON
fi
cmake --build "$BLD" --target "$TARGET" -j "${GGC_JOBS:-$(nproc)}"

# --- stage ---------------------------------------------------------------------------------------
BIN="$BLD/$EXE"
rm -rf "$STAGE"; mkdir -p "$STAGE/libs"
cp "$BIN" "$STAGE/"
aarch64-linux-gnu-strip --strip-unneeded "$STAGE/$PROGRAM"
search="$BLD/_deps $FFMPEG/lib"
# Libraries that Ubuntu 24.04 itself has for arm64 are on the phone too: they are not bundled.
is_system_library() {
  local dir
  for dir in /usr/lib/aarch64-linux-gnu /lib/aarch64-linux-gnu /usr/aarch64-linux-gnu/lib; do
    [ -e "$dir/$1" ] && return 0
  done
  return 1
}
copy_deps() {
  local lib f
  for lib in $(aarch64-linux-gnu-readelf -d "$1" | sed -n 's/.*Shared library: \[\(.*\)\]/\1/p'); do
    [ -e "$STAGE/libs/$lib" ] && continue
    is_system_library "$lib" && continue
    f=$(find $search -name "$lib" \( -type f -o -type l \) 2> /dev/null | head -n 1)
    if [ -z "$f" ]; then echo "MISSING: $lib"; exit 1; fi
    cp -L "$f" "$STAGE/libs/$lib"
    aarch64-linux-gnu-strip --strip-unneeded "$STAGE/libs/$lib"
    echo "bundled: $lib"
    copy_deps "$STAGE/libs/$lib"
  done
}
copy_deps "$STAGE/$PROGRAM"
du -sh "$STAGE"
echo "staged in $STAGE"
