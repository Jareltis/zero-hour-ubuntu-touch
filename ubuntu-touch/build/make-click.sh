#!/bin/bash
# Make the click package from the staged build (build.sh). The package holds the program, its
# libraries, the launcher script, the renderer settings and the licenses - and no game data.
# Needs the "click" tool (setup-host.sh installs it).
# Environment: GGC_GAME, GGC_WORK, GGC_BUILD_DIR, GGC_STAGE_DIR, GGC_FFMPEG_PREFIX as in build.sh;
#              GGC_CLICK_OUT  where the .click file goes (default $GGC_WORK)
# The package files are in ../click (Generals) or ../click-zh (Zero Hour); Bgfx.ini is shared.
set -euo pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
SRC=$(cd "$HERE/../.." && pwd)
WORK=${GGC_WORK:-$HOME/.cache/generals-ut}
case "${GGC_GAME:-generals}" in
  generals) PROGRAM=generalsv;  CLICK="$HERE/../click";    SUFFIX="" ;;
  zerohour) PROGRAM=generalszh; CLICK="$HERE/../click-zh"; SUFFIX="-zh" ;;
  *) echo "GGC_GAME must be generals or zerohour"; exit 1 ;;
esac
BLD=${GGC_BUILD_DIR:-$WORK/build-aarch64$SUFFIX}
STAGE=${GGC_STAGE_DIR:-$WORK/stage$SUFFIX}
FFMPEG=${GGC_FFMPEG_PREFIX:-$WORK/ffmpeg-aarch64}
OUT=${GGC_CLICK_OUT:-$WORK}
[ -x "$STAGE/$PROGRAM" ] || { echo "nothing staged in $STAGE: run build.sh first"; exit 1; }

NAME=$(sed -n 's/^ *"name": *"\([^"]*\)".*/\1/p' "$CLICK/manifest.json")
ROOT="$WORK/click/$NAME"
rm -rf "$WORK/click"; mkdir -p "$ROOT/libs" "$ROOT/licenses"
cp "$CLICK/manifest.json" "$CLICK"/*.apparmor "$CLICK"/*.desktop "$CLICK/run.sh" "$CLICK/icon.png" "$ROOT/"
cp "$HERE/../click/Bgfx.ini" "$ROOT/"
cp "$STAGE/$PROGRAM" "$ROOT/"
cp "$STAGE"/libs/* "$ROOT/libs/"
chmod +x "$ROOT/run.sh" "$ROOT/$PROGRAM"

# licenses: the game's (GPL v3 with EA's additional terms) and those of every bundled component
L="$ROOT/licenses"
cp "$SRC/LICENSE.md" "$L/GeneralsGameCode-LICENSE.md"
cp "$HERE/../THIRD_PARTY.md" "$L/"
D="$BLD/_deps"
cp "$D/sdl3-src/LICENSE.txt"              "$L/SDL3-LICENSE.txt"
cp "$D/openal_soft-src/COPYING"           "$L/OpenAL-Soft-COPYING.txt"
cp "$D/bgfx_cmake-src/bgfx/LICENSE"       "$L/bgfx-LICENSE.txt"
cp "$D/bgfx_cmake-src/bx/LICENSE"         "$L/bx-LICENSE.txt"
cp "$D/bgfx_cmake-src/bimg/LICENSE"       "$L/bimg-LICENSE.txt"
cp "$D/bgfx_cmake-src/LICENSE"            "$L/bgfx.cmake-LICENSE.txt"
cp "$D/gamemath-src/LICENSE.md"           "$L/GameMath-LICENSE.md"
cp "$D/gamespy-src/LICENSE"               "$L/GameSpy-SDK-LICENSE.txt"
cp "$D/stb-src/LICENSE"                   "$L/stb-LICENSE.txt"
cp "$FFMPEG/share/licenses/ffmpeg/COPYING.LGPLv2.1" "$L/FFmpeg-COPYING.LGPLv2.1.txt"

mkdir -p "$OUT"
(cd "$WORK/click" && click build --no-validate "$NAME" > /dev/null)
mv -f "$WORK/click/"*.click "$OUT/"
ls -la "$OUT"/*.click
