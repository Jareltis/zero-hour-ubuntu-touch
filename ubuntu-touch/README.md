# Generals and Zero Hour on Ubuntu Touch (unofficial port)

A port of the real-time strategy game *Generals* (2003) and of its expansion *Zero Hour* to phones
running Ubuntu Touch: two separate apps, built from the same source tree. It is built from the
source code that Electronic Arts released under the GPL in 2025, through the community projects [TheSuperHackers/GeneralsGameCode](https://github.com/TheSuperHackers/GeneralsGameCode)
and [bobtista/GeneralsGameCode](https://github.com/bobtista/GeneralsGameCode) (Linux support with the
bgfx renderer, SDL3, OpenAL and FFmpeg). The port starts from commit `36bcb4a` of the latter; the Git
history of these projects is part of this repository.

**This repository contains no game data.** To play you need your own copy of the game (for example
the Steam version); the port reads its data files.

> Not affiliated with or endorsed by Electronic Arts. "Command & Conquer" is a trademark of
> Electronic Arts Inc. This is a modified version of the program released by EA.

Русская версия: [README.ru.md](README.ru.md).

## Status

- Tested on a Xiaomi Redmi Note 8 Pro (Mali-G76 GPU) with Ubuntu Touch 24.04-1.6, with the game data
  of the Steam release (version 1.08, English).
- Generals, tested: menus, skirmish against the AI, saving and loading, LAN play (see below),
  switching apps and back. The campaign was not played through.
  Performance at High detail and the default 67 % render scale: 29.8 frames per second on average
  over a 25-minute skirmish (the game is capped at 30), no throttling.
- Zero Hour (Steam release 1.04, English), tested: menus, skirmish, Generals' Challenge, buying
  general's powers, saving and loading, the intro movies, LAN play against a PC, switching apps and
  back, the start of the first USA campaign mission. Skirmish at High detail: 29.5 fps on average
  over 8 minutes. The campaign mission is heavier: about 20 fps (see Known limitations).

## What the port adds

- **OpenGL ES 3 rendering** (bgfx) on Wayland. Landscape picture with a render scale (by default the
  game renders at 2/3 of the screen resolution and is stretched to the full screen). If the phone
  shell hands the game a portrait window, the picture is rotated in a final pass.
- **Touch controls:**

  | Gesture | Action |
  |---|---|
  | tap | left click (double tap: select all units of that type) |
  | drag with one finger | selection box; at the screen edge the map scrolls while the finger rests |
  | long press | right click (deselect, cancel; move order on the minimap) |
  | two fingers | move the map; in menus, lists and windows open over the game: scroll |
  | fast two-finger swipe | the map keeps gliding (touch to stop); swipes in a row add up |
  | pinch | zoom (over the map) |
  | short two-finger tap | right click; two of them in a row reset the camera |
  | twist two fingers | rotate the camera (off by default, see TOUCH OPTIONS) |
  | minimap: tap / drag | move the camera there / take it along |

  With the shell map on, the main menu appears after the first touch (the original waits for the
  mouse to move).
- **The phone's on-screen keyboard** for the game's text fields (tested with the player name and the
  chat of the LAN lobby). The game talks to the Maliit input method server directly, because Lomiri
  offers ordinary Wayland applications no text input protocol. The keyboard comes up when you tap a
  field, goes away when you tap elsewhere, and the picture moves up while it covers the field you
  type into.
- **TOUCH OPTIONS**, a block of its own in the game's Options menu below the network settings: pan
  speed, render scale (applies from the next start), glide after a swipe, twist to rotate. They are
  stored in the game's own `Options.ini`. On a touchscreen the menu is taller than the screen and
  scrolls like a page: drag it with one finger where there is no control, or with two fingers
  anywhere (also during a match).
- **LAN play** between copies of this port (see below).
- Phone integration: the screen stays on while the game is in front (only then); the game's busy
  threads run on the fast CPU cores; a crash writes a stack trace to the log.
- Fixes of the engine that also matter elsewhere, among them: models drawn without textures at High
  detail (bgfx renderer), drop-down list entries that could not be selected or were hidden behind
  other parts of a menu, movie sound starting before the picture, Linux fixes of the base game that
  the fork only had for Zero Hour; dark squares instead of smoke on OpenGL ES (the renderer's
  texture arrays had no storage there); a window that was partly see-through (the home screen
  wallpaper showed through smoke, construction and decals, because the game left alpha below 1 in
  the window).
- The intro movies can be skipped with a tap (the original only knew the Esc key).

## Installing

1. **Game data.** From your copy of the game (Steam: `steamapps/common/Command and Conquer Generals`)
   copy all `*.big` files and the `Data` folder (about 1.6 GB) to the phone, into
   `~/.local/share/generals.ggc-port/`. With USB file transfer, put them into the phone's
   `Downloads` folder first, then move them in the Terminal app:

   ```sh
   mkdir -p ~/.local/share/generals.ggc-port
   mv ~/Downloads/<your folder>/* ~/.local/share/generals.ggc-port/
   ```

   The program files of the game (`*.exe`, `*.dll`) are not needed.
2. **The port.** Put the click package (from a release, or built as described below) into the
   phone's `Downloads` folder and install it in the Terminal app. The Generals package is released
   with the port of the base game,
   [generals-ubuntu-touch](https://github.com/Jareltis/generals-ubuntu-touch/releases); the Zero Hour
   package with this repository. Ubuntu Touch 24.04 has no `pkcon`; this asks the system's click
   installer directly:

   ```sh
   gdbus call --system --dest com.lomiri.click --object-path /com/lomiri/click \
     --method com.lomiri.click.Install "$HOME/Downloads/generals.ggc-port_0.1.0_arm64.click"
   ```

   (with the file name of your package). To remove it: the same command with
   `--method com.lomiri.click.Remove generals.ggc-port`. Both were tried on Ubuntu Touch 24.04-1.6.
   The package uses the `unconfined` AppArmor template; running it confined was not tried yet.
3. Start "Generals (port)" from the app drawer. The log of the last run is
   `~/.cache/generals.ggc-port.log`.

### Zero Hour

The same steps with the Zero Hour package (`zerohour.ggc-port`, in the app drawer as
"Zero Hour (port)"):

1. Copy the files of your copy of Zero Hour (Steam: `steamapps/common/Command & Conquer Generals -
   Zero Hour`: all `*.big` files, the `Data` folder and the `ZH_Generals` folder, about 2.7 GB) to
   `~/.local/share/zerohour.ggc-port/`. Zero Hour also needs the archives of the base game; the
   Steam release has them in its `ZH_Generals` folder. Without that folder the package takes them
   from the data of the Generals package (`~/.local/share/generals.ggc-port`), if that is there.
2. Install `zerohour.ggc-port_0.1.0_arm64.click` with the `gdbus` command above (remove it with
   `--method com.lomiri.click.Remove zerohour.ggc-port`).
3. The log of the last run is `~/.cache/zerohour.ggc-port.log`; settings and saves are in
   `~/.local/share/Command and Conquer Generals Zero Hour Data/`.

## Building

On an Ubuntu 24.04 x86_64 machine (a PC or WSL2), in `ubuntu-touch/build`:

```sh
sudo ./setup-host.sh          # cross compiler and arm64 libraries (changes the apt sources, see the script)
./build-host-shaderc.sh       # bgfx's shader compiler for the build machine
./build-ffmpeg-aarch64.sh     # a minimal LGPL FFmpeg for the phone
./build.sh                    # the game; staged in ~/.cache/generals-ut/stage
./make-click.sh               # the click package, in ~/.cache/generals-ut
GGC_GAME=zerohour ./build.sh        # Zero Hour; staged in ~/.cache/generals-ut/stage-zh
GGC_GAME=zerohour ./make-click.sh   # its click package
```

The scripts take their directories from environment variables (`GGC_WORK`, `GGC_BUILD_DIR`, ...),
see their headers. The package files are in `click/` (Generals) and `click-zh/` (Zero Hour).

## Settings

Environment variables read by the game (the click launcher `click/run.sh` sets the defaults):

| Variable | Meaning |
|---|---|
| `GGC_ROTATE` | `auto` (rotate only a portrait window), `auto270`, `90`, `270` |
| `GGC_RENDER_SCALE` | 0.25-1.0, fraction of the screen resolution; if not set, *Scale* from TOUCH OPTIONS (default 0.6667) |
| `GGC_TOUCH_CONTROLS` | `1`: touch controls |
| `GGC_TOUCH_INERTIA`, `GGC_TOUCH_ROTATE` | `1`/`0`: override *Glide after a swipe* and *Twist to rotate* of TOUCH OPTIONS |
| `GGC_TOUCH_PAN_SPEED` | factor 0.5-4 (`1.5` = 150 %): overrides *Pan speed* of TOUCH OPTIONS |
| `GGC_SCREEN_KEYBOARD` | `0`: do not use the on-screen keyboard |
| `GGC_LAN_UNICAST` | `1`/`0`: also send lobby announcements directly to known players (default: only under WSL) |
| `GGC_BIG_CORES` | `0`: do not keep the busy threads on the fast CPU cores |
| `GGC_KEEP_SCREEN_ON` | `0`: let the screen turn off |
| `GGC_CRASH_HANDLER` | `0`: no stack trace on a crash |
| `GGC_BGFX_NO_WARMUP` | `1`: do not compile the shaders while the game loads |
| `GGC_STARTUP_TRACE` | `1`: log the timing of the startup and of the intro movie |

Renderer settings (shadows, post effects; everything heavy is off by default): `Data/INI/Bgfx.ini`
in the game data folder, copied there from the package on the first start. Render scale 75 % gives
about 28-29 fps, 100 % about 20 fps (GPU-bound); 67 % is the default.

## LAN play

- Works **only between copies of this port, and both sides must run the same build.** The lobby
  checks the game version and data, but it cannot tell two builds of the port apart; different
  builds would start a match and then drift out of sync.
- **The original Windows game cannot join** (and cannot be joined): the version check refuses it,
  and the port computes the game deliberately differently from the original (math that gives the
  same results on ARM and x86, `RETAIL_COMPATIBLE_CRC 0`). A modified version that passes the check
  would desync within minutes.
- A PC opponent is possible: run the port on the PC, see [tools/pc-wsl](tools/pc-wsl/README.md).
- Tested: two desktop copies in two network namespaces; phone against a PC (WSL): lobby, joining, and
  three minutes of a match with building and movement on both sides without desync. Two phones were
  not tested.
- Chat in the lobby and on the game setup screen works; during a match a touchscreen has no way to
  open the chat (on a PC: Enter).

## Known limitations

- Zero Hour campaign: the first USA mission runs at about 20 fps even at Low detail. The scene has
  about three times the draw calls of a skirmish, and on this phone the cost of each draw call
  limits the frame rate (a lower render scale does not help). The main menu at High detail is slow
  as well (10-17 fps), because of the busy naval battle behind it.
- No chat input during a match on a touchscreen.
- The frame rate stays at the game's 30; more was not tried.
- Compiled shaders are not cached between runs: every start spends about four seconds compiling
  them while the splash screen shows (only a small part of it overlaps with loading the game data).
  The intro movie starts after that, with picture and sound together.

## Development tools

- `tools/touchgen.py`: writes gesture scripts for the game's test feed (`GGC_TOUCH_LIVE`).
- `tools/fake_maliit.py`: a stand-in for the Maliit server, to test the on-screen keyboard on a
  desktop (`MALIIT_SERVER_ADDRESS`).
- `tools/make-icon.py`: makes the launcher icon from the game's own icon
  (`Generals/Code/Main/Generals.ico`, for Zero Hour `GeneralsMD/Code/Main/Generals.ico`; both are part
  of the source code that Electronic Arts released).

## Credits

- Electronic Arts: the original game and the release of its source code.
- TheSuperHackers: the GeneralsGameCode community project.
- Bobby Battista (bobtista): Linux and macOS support with bgfx, SDL3, OpenAL and FFmpeg.
- The Ubuntu Touch port: see the Git history. It was developed with the help of an AI coding
  assistant (Claude by Anthropic).
- Libraries: see [THIRD_PARTY.md](THIRD_PARTY.md).

## Contributing

A personal project: pull requests and issues are switched off. To take the port in another
direction, fork it (see [CONTRIBUTING.md](../CONTRIBUTING.md)).

## License

GNU General Public License v3 or later, with the additional terms of Electronic Arts: see
`LICENSE.md` in the repository root. In short: no rights to EA's trademarks, no claim of affiliation
with EA, and modified versions must be marked as such. The game's data files are not covered by
this license and are not part of this repository.
