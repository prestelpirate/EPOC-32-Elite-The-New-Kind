# Elite: The New Kind for EPOC32

A port of *Elite - The New Kind* (Christian Pinder's C re-engineering of the BBC Elite) to EPOC Release 5, for the
**Psion Series 7 and netBook** (StrongARM SA-1100, 190 MHz). There is no ARM710 build, so it does not target the Series 5mx or the Revo.

Version **1.0**. Tested on a Psion netBook and a Series 7.

## What you get

- The full game: flight, combat, trading, both missions, the charts, saved commanders and the game settings screen.
- The original 512 x 514 picture at 1:1 on the 640 x 480 screen, in the game's own 256 colours.
- Solid and wireframe ships, fractal, SNES, green and wireframe planets, and the anti-aliased wireframe option.
- Sound effects and both tunes (the Elite theme and The Blue Danube), each switchable in Game Settings.
- An icon on the Extras bar.

## Screenshots

Taken on a Psion netBook, 640 x 480.

![The title screen: the rotating Cobra Mk III and the Load New Commander prompt](docs/screenshots/main-screen.jpg)

*The title screen with the rotating ship. In the capture, 29 rows of pixels (rows 301 to 329) were corrupted, which hid the "Original Game (C) I.Bell & D.Braben." line and part of the border on both sides. Those rows were rebuilt from the game's own rendering of the same screen, with the same palette. The rest of the image is unaltered.*

![The market prices screen at Lave](docs/screenshots/market.jpg)

*Market prices at Lave.*

![The short range chart centred on Lave](docs/screenshots/short-range.jpg)

*The short range chart.*

The screenshots are EPOC multi-bitmap files converted to JPEG with `tools/mbm2jpg.py`.

## Installing

1. Extract the zip **to the root of a CompactFlash card** (or copy its contents to the root of the C: drive).
   This creates `\System\Apps\NewKind\`, which holds `newkind.app`, `newkind.exe`, `newkind.rsc`, `newkind.aif`,
   `newkind.cfg` and the game data in `data\` (about 2 MB).
2. New Kind appears on the Extras bar. Tap it to start.

The Series 7 and netBook have the EPOC C library (`estlib.dll`) in ROM, so nothing else is needed. Start the game from the `.app` icon: the ER5 System screen
cannot start `newkind.exe` directly, so `newkind.app` is a small launcher that starts it.

Saved commanders (`<NAME>.nkc`), the list of them (`commanders.lst`) and `newkind.cfg` are kept in `\System\Apps\NewKind\` on the same drive.

## Keys

The Series 7 keyboard has no function key row, so **F1 to F11 are the number row** (`1 2 3 4 5 6 7 8 9 0 -`). Fn plus the number keys, which the OS
delivers as F-keys, work too. Press **?** (or the Menu key) at any time for this list on screen.

| Key | Action |
|---|---|
| `1` | Launch (when docked) / Front view |
| `2` `3` | Rear view, Left view |
| `4` | Right view in flight / Equip ship when docked |
| `5` `6` | Galactic chart, Short range chart |
| `7` | Data on the selected planet |
| `8` | Market prices: Up/Down select, Right buy, Left sell |
| `9` `0` | Commander status, Inventory |
| `-` | Options: save, load, game settings, quit (Up/Down, Enter) |
| `A` | Fire |
| `S` / `X` | Dive / climb (Up / Down arrows too) |
| `,` / `.` | Roll left / right (Left / Right arrows too) |
| Space / `/` | Faster / slower |
| `M` `T` `U` | Fire, target, disarm a missile |
| `E` | ECM |
| Tab | Energy bomb |
| `H`, Ctrl+`H` | Hyperspace, galactic hyperspace |
| `J` | Warp jump |
| `C` / `D` | Docking computer on / off |
| Esc | Escape pod |
| `P` / `R` | Pause / resume |
| Charts: arrows, `D`, `F`, `O` | Move the cross-hairs, distance, find planet by name, back to home |
| Intro: `Y` / `N` / Space | Load a commander / new commander / leave the ship parade |
| `?` or Menu | Key help |
| Ctrl+`Q` | Quit the game |

Flight keys work while held (the window server reports key down and key up). On the docked screens one key press does one thing, as in the PC game.

### Saving and loading

Options (`-`) then **Save Commander**: type a name (letters and digits), Enter. It is stored as `<NAME>.nkc` (the original 256 byte commander
format, so the files are compatible with the PC game). **Load Commander** (also `Y` on the first screen) lists the commanders saved on this
machine; Up/Down, Enter. Esc cancels both.

### Game settings

Options (`-`) then **Game Settings**: Graphics (solid or wireframe), Anti Alias, Planet Style, Planet Description, Instant Dock, Sound, and Music.
**Save Settings** writes them to `newkind.cfg`. The game speed is a line in `newkind.cfg` (75 by default; a lower number is faster) and is not on the settings screen.

## Sound

The ER5 sound driver plays **8 kHz A-law** data, one block at a time. It does not mix, and the SDK has no MIDI, so:

- The 14 effects were converted to 8 kHz A-law (135 KB in all, held in memory).
- **Music is pre-rendered.** `danube.mid` and `theme.mid` were rendered once on Linux with timidity and a General MIDI sound font, then converted to A-law and
  **streamed from the card** (`theme.al` is 0.70 MB, `danube.al` 1.09 MB). It sounds like that sound font at 8 kHz, which is narrower than the PC.
- **Mixing is done in software** (`epoc/epocsnd.cpp`): up to 6 effects plus the music are summed 100 ms at a time and re-encoded. The frame loop only checks
  whether a block has finished and never waits for the driver, so sound cannot stall a frame.
- If the machine has no usable sound device the game runs silent.

**Sound** and **Music** are separate settings. Turning Music off stops it at once; turning it on again restarts the tune for the current screen. The speaker
volume is the machine's own volume setting.

## Known limitations

- **Moving objects blur and flicker.** Ships, stations, asteroids and planets show a ghosted, doubled image while they move. The status panel and the
  rest of the screen are clean. The same blur shows in other applications on the machine that redraw a lot of the screen, and it did not change when the game
  drew only the changed part of the picture, drew wireframe ships, or turned the anti-aliasing off. The game's own frames are clean (checked pixel by pixel in a
  host build), and frames arrive evenly (about 11 a second in a busy scene), so it is the display panel's response time, not the game. It is not fixed.
- **Speed.** The game runs about 11 frames a second in a busy scene and slows to about 8 when most of the picture is moving.
- **No joystick.** The PC code polled an Allegro joystick.
- **No Windows file picker.** The name-entry and commander-list screens replace it.
- **Music quality.** See "Sound".

## Building from source

Requirements: a working [psion_cpp_sdk_linux](https://github.com/static-void/psion_cpp_sdk_linux) install (gcc 3.0 cross compiler, wine, makmake),
Python 3 with Pillow, and `zip`. The game data in `data/` is already in the repository, so the first two steps are only needed to remake it.

```sh
export SDK=/path/to/psion_cpp_sdk_linux
python3 tools/make_assets.py ../newkind data       # optional: elite.dat + scanner.bmp -> data/*.fnt, *.spr, *.pal, scanner.raw
python3 tools/make_sound.py ../newkind data/sound  # optional: wav + mid -> 8 kHz A-law (needs numpy, scipy, timidity, ffmpeg)
./build.sh                                         # StrongARM build -> $EPOCROOT/epoc32/release/marm/rel/newkind.exe
launcher/build.sh newkind 0x10005a47               # newkind.app + newkind.rsc (prebuilt copies are in launcher/)
(cd icon && python3 make_icon.py 0x10005a47)       # newkind.aif (prebuilt in icon/)
./package.sh dist                                  # stage System/Apps/NewKind and write the zip
```

`build.sh` symlinks this tree into `$EPOCROOT/newkind` because makmake needs the project under EPOCROOT. The original game source is expected in `../newkind`
only by the two optional data steps.

### Tests

`tests/run_all.sh` runs every off-device test and exits non-zero on the first failure:

- `planet_line_test.c`: the planet-line speed-up against the original divide, on 3 million random lines (604 million pixels), 0 differences.
- `alaw_test.c`: the A-law tables against a G.711 reference decoder.
- `mixer_test.cpp`: the software mixer with a fake file and sound API (clipping, overload, starting music from cold).
- `host_smoke.sh`: builds the game core for Linux against a scripted stand-in for the window server (`tests/host/nkw_host.c`), flies a scripted game for
  1500 frames and checks that the last frame is not blank.

`tools/check_imports.py <exe> <rom-image>` checks that every DLL the exe imports, and the highest function number used in each, exists in a Series 7 OS image.

### Layout

| Path | Contents |
|---|---|
| `src/` | The game (unchanged except where listed under "Changes to the game") plus the replacement modules `nk_gfx.c`, `nk_main.c`, `nk_kbd.c`, `nk_sound.c` |
| `epoc/` | `epocwin.cpp`: window server, off-screen 256 colour bitmap, key down and up events; `epocsnd.cpp`: the sound mixer; `nkwin.h`, `nksnd.h`: their C interfaces |
| `compat/` | `prelude.h` (forced include), `snprintf`, the fixed `va_start` (estlib's is wrong for arguments narrower than int), `stdint` |
| `group/` | `newkind.mmp` and `cxxflags.sed` |
| `launcher/` | The generic `.app` launcher with this game's UID (`0x10005a47`) |
| `icon/` | `make_icon.py` renders the Cobra Mk III from `cobra3.json` (the points and edges from `shipdata.c`); `aif.py` writes `newkind.aif` |
| `data/` | Converted artwork and sound, and `newkind.cfg.default` |
| `tools/` | `make_assets.py`, `make_sound.py`, `check_imports.py`, `mbm2jpg.py` (EPOC screenshot to JPEG) |
| `tests/` | The off-device tests above |
| `docs/screenshots/` | The screenshots shown above |

### Porting notes

- **Graphics.** The game draws through 29 `gfx_*` functions. `nk_gfx.c` implements them over one 8-bit frame buffer (512 x 514, the Allegro build's layout):
  lines, circle, filled circle, scan-line polygon fill, triangle, text from the game's two fonts, sprites, the scanner panel, XOR mode for the chart
  cross-hairs, and the depth-sorted polygon queue of the original. `nkw_present` converts it into an `EColor256` `CFbsBitmap` through a 256-entry table and
  `BitBlt`s the whole visible frame to the full-screen window once per frame. No clear, no `BeginRedraw`: those are used only for window-server redraw events.
- **Palette.** The game's palette comes from `scanner.bmp`. The window bitmap is `EColor256`, a fixed colour cube, so each game colour is mapped to the nearest
  cube entry with `TRgb::Color256()`.
- **Screen size.** The game is 514 rows high and the screen is 480. In the cockpit views the top rows of the sky (only the view name and the hyperspace counter are drawn
  there) are cut off, so the whole scanner stays visible. The crop is computed from the screen height the window server reports. Docked screens show the top rows.
- **Frame loop.** The Allegro timer is replaced by `nkp_frame_wait()`: a frame is presented no sooner than `speed_cap` ms after the previous one, measured with
  `User::TickCount()` (1/64 s). While waiting it services window events.
- **Keyboard.** `EEventKeyDown` and `EEventKeyUp` give held state for flight. Menu screens use the original blocking `readkey()` pattern.
- **Files.** The original used relative file names and Allegro's file picker. All paths are now `<exe folder>/...`, taken from the process file name. `newscan.cfg` is
  no longer read; its stock values are compiled in.
- **Music files.** The tunes are opened and read by position with `EFileShareAny`, in small chunks, never whole: they are 0.7 and 1.1 MB and the Series 7 has 16 MB.
- **64-bit divide.** EPOC has no `__divdi3`. The anti-aliased line code, which divided 64-bit values, uses a 32-bit long division instead.
- **Speed.** The StrongARM has no floating point unit and the game does its vector maths in `double`, which is a library call per operation. The fractal planet did two
  integer divides per pixel; its line routine now carries the quotient and remainder along (proved identical to the original on 3 million lines). The vector code does one
  divide and several multiplies where it did several divides.

### Changes to the game

All in `src/`.

- `random.c`, `space.c`: removed the Allegro includes.
- `config.h`: `RES_512_512` (the 512 x 512 layout, scale 2) instead of `RES_800_600`, which only added an offset for the 800 x 600 window.
- `file.c`: all file names go through `nkp_user_path`; the scanner config is built in.
- `swat.c`, `add_new_ship`: (1) `x*x + y*y + z*z` overflowed `int` for the planet (z = 65536); the wrapped value is kept but computed as `unsigned` so it is defined.
  (2) `initial_flags[ship_type]` was read at index -1 and -2 for the planet and sun, before the start of the array (undefined behaviour, found by AddressSanitizer);
  they now get no flags.
- `vector.c`, `threed.c`, `space.c`: fewer divides. `threed.c` `render_planet_line`: incremental quotient and remainder.
- `options.c`, `file.c`, `elite.c`, `elite.h`: the Sound and Music settings, saved as two extra lines after the scanner line in `newkind.cfg`. Old config files load as before.
  `read_cfg_line` now stops at end of file (it looped forever on a short file).
- `alg_main.c` became `nk_main.c`, `alg_gfx.c` became `nk_gfx.c`, `keyboard.c` became `nk_kbd.c`, `sound.c` became `nk_sound.c`.

## Licence

See `LICENSE-NOTES.txt`. In short: Elite is copyright Ian Bell and David Braben. New Kind is by Christian Pinder, and its source distribution states no licence, so
this repository grants none for the game, its source, its artwork or its sound. The port code (`epoc/`, `compat/`, `launcher/`, `icon/`, `tools/`, `tests/`, the build
scripts and the new `nk_*.c` files) is released under the GNU GPL v3 or later.
