#!/bin/sh
# Launcher of the Zero Hour click package. The game data (the *.big files and the Data folder of your
# own copy of Zero Hour) is looked up in $GGC_ZEROHOUR_DATA, then in ~/.local/share/zerohour.ggc-port.
# Zero Hour also needs the archives of the base game: they are taken from the ZH_Generals folder that
# the Steam release of Zero Hour has inside its own folder, or else from the data of the Generals
# package (~/.local/share/generals.ggc-port), or from $GGC_GENERALS_DATA.
# The log of the last run is ~/.cache/zerohour.ggc-port.log (the one before: .log.1).
APPDIR=$(cd "$(dirname "$0")" && pwd)
DATA=""
for d in "${GGC_ZEROHOUR_DATA:-}" "$HOME/.local/share/zerohour.ggc-port"; do
  if [ -n "$d" ] && [ -f "$d/INIZH.big" ]; then DATA=$d; break; fi
done
BASE=""
for d in "${GGC_GENERALS_DATA:-}" "$DATA/ZH_Generals" "$HOME/.local/share/generals.ggc-port"; do
  if [ -n "$d" ] && [ -f "$d/INI.big" ]; then BASE=$d; break; fi
done
mkdir -p "$HOME/.cache"
LOG="$HOME/.cache/zerohour.ggc-port.log"
[ -f "$LOG" ] && mv -f "$LOG" "$LOG.1"
if [ -z "$DATA" ]; then
  echo "Game data not found. Copy the files of your copy of Zero Hour (with its ZH_Generals folder) to $HOME/.local/share/zerohour.ggc-port" > "$LOG"
  exit 1
fi
if [ -z "$BASE" ]; then
  echo "The base game's archives were not found: copy the ZH_Generals folder of your Zero Hour copy along, or install the Generals package with its data." > "$LOG"
  exit 1
fi
# the port's renderer settings, unless there are some already
mkdir -p "$DATA/Data/INI"
[ -f "$DATA/Data/INI/Bgfx.ini" ] || cp "$APPDIR/Bgfx.ini" "$DATA/Data/INI/Bgfx.ini"

export CNC_GENERALS_INSTALLPATH="$BASE"
export SDL_VIDEO_DRIVER=wayland
export ALSOFT_DRIVERS=${ALSOFT_DRIVERS:-pulse}
export GGC_ROTATE=${GGC_ROTATE:-auto}
export GGC_TOUCH_CONTROLS=${GGC_TOUCH_CONTROLS:-1}
# Render scale picked in the game's Options menu (TOUCH OPTIONS, "Scale"): the game stores it in its
# Options.ini as TouchRenderScale, in percent, and it applies from the next start.
if [ -z "${GGC_RENDER_SCALE:-}" ]; then
  OPTIONS="${XDG_DATA_HOME:-$HOME/.local/share}/Command and Conquer Generals Zero Hour Data/Options.ini"
  PCT=$(sed -n 's/^TouchRenderScale *= *\([0-9][0-9]*\)[[:space:]]*$/\1/p' "$OPTIONS" 2>/dev/null | head -n 1)
  case "$PCT" in
    100) GGC_RENDER_SCALE=1 ;;
    67) GGC_RENDER_SCALE=0.6667 ;;
    [3-9][0-9]) GGC_RENDER_SCALE=0.$PCT ;;
  esac
fi
export GGC_RENDER_SCALE=${GGC_RENDER_SCALE:-0.6667}
export GGC_SHADOW_MAP_SIZE=${GGC_SHADOW_MAP_SIZE:-512}
export LD_LIBRARY_PATH="$APPDIR/libs"
cd "$DATA" || exit 1
exec "$APPDIR/generalszh" "$@" >> "$LOG" 2>&1
