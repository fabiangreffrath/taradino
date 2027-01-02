# Taradino

[![Taradino Icon](https://raw.githubusercontent.com/fabiangreffrath/taradino/main/misc/taradino.png)](https://github.com/fabiangreffrath/taradino)

This is a port of Apogee's 3D action title Rise of the Triad, originally
released in 1994. This port duplicates the functionality of the original
game on modern operating systems, including Linux, Windows, and macOS.

Portability fixes include support for 64-bit and big-endian systems.

This port makes use of the Simple Direct Media Layer, or SDL. Sound effects are
decoded with libsndfile and mixed with OpenAL Soft, and MIDI music is synthesized with FluidSynth and a
soundfont.
Optional OPL3/AdLib music synthesis is supported by using libADLMIDI, which is
also used as a fallback if no soundfont can be found.

## Features

- A single executable handles both the shareware and the registered version of
  the game; the version is detected at runtime from the game data found.
- The game renders at 320x200 or 640x400, both with aspect ratio correction.
  The user interface (status bar, messages, crosshair, ...) scales with the
  resolution.
- Sound effects are mixed with OpenAL Soft, with optional 3D audio and a
  headphones mode (HRTF).
- Modern gamepad support.
- Optional OPL3/AdLib music synthesis using the DMXOPL bank when built with
  libADLMIDI.
- Runs in web browsers, with touch controls for phones and saved games.

## Game Data

Taradino requires the data files of the original game. It looks for
`darkwar.wad` (registered version) first and falls back to `huntbgin.wad`
(shareware version). If neither is found, the game exits with an error.

If the `datadir` parameter is given, only the directory specified with it is
searched, e.g. `taradino datadir /path/to/rott`. Otherwise, the data files are
searched for in the following locations, in this order:

1. the current directory
2. the directory of the executable
3. the directory set at build time with `-DTARADINO_DATADIR=<path>`
4. `$XDG_DATA_HOME/games/rott` and `$XDG_DATA_DIRS/games/rott` (not on Windows)
5. the default installation directories of the Steam, GOG and Heroic versions

Savegames, high scores, the configuration and screenshots are stored in a
per-user directory, in a subdirectory named `darkwar` or `huntbgin`, depending
on the detected version.

## Known Issues

- Demos go out of sync.
- No netplay support.

## Building

Building Taradino requires GCC (or another C99 compiler), CMake, the
development packages for SDL3, OpenAL Soft, libsndfile and FluidSynth (and
libADLMIDI, if you like).
After installing, you can run the following commands to build:

```sh
cmake -B build -DCMAKE_BUILD_TYPE=Release -S.
cmake --build build
```

The following CMake options are available:

| Option                         | Description                                  |
| ------------------------------ | -------------------------------------------- |
| `TARADINO_DATADIR`             | Additional directory to search for game data |
| `TARADINO_WARNINGS_AS_ERRORS`  | Treat all compiler warnings as errors        |
| `TARADINO_ASAN`                | Build with Address Sanitizer                 |

Without `CMAKE_BUILD_TYPE`, CMake builds the `Release` type.

`taradino bench <level>` measures how long drawing a level takes, and prints
checksums of the pictures and of the state of the game.

Run `taradino help` for a list of command line parameters, or see the manual
page `taradino(6)`.

## Web Version

`web/build.sh` needs the [Emscripten SDK](https://emscripten.org) (tested with
6.0.12) and the game data in `res`. Everything for the web server is in
`build-web/dist` afterwards.

```sh
EMSDK=~/emsdk DATA=/path/to/rott web/build.sh
```

Don't publish the data of the registered version.

- **Browsers**: The game waits with JavaScript Promise Integration (JSPI).
  Chrome and Edge have it since version 137, Firefox since 153 and Safari since
  27 (iOS 27). Other browsers show a message. Only Chromium has been tested.
- **Saved games**, high scores and settings are kept in the browser's
  `localStorage`. They can't be exchanged with the other versions.
- **Music** is always AdLib, by libADLMIDI, which saves the download of a
  soundfont.
- **Command line parameters** are part of the address:
  `?arg=warp&arg=3`

| Touch control | In the game                                | In menus | On the map |
| ------------- | ------------------------------------------ | -------- | ---------- |
| Pad           | Walk and turn, run when pushed to the edge | Choose   | Scroll     |
| Big button    | FIRE, and drag to turn                     | OK       | Zoom in    |
| Small buttons | WEAPON, USE, MAP, and ☰ for the menu       | BACK     | Zoom out, BACK |
| Picture       | Drag to turn and to look up and down       |          |            |

`web/test.mjs` plays the web version in a browser and reports errors. It needs
Node.js and a Chromium browser, e.g. `BROWSER=chromium web/test.mjs`. See
[doc/web-performance.md](doc/web-performance.md) for measurements.

## Changes

See [CHANGELOG.md](CHANGELOG.md) for the list of changes between releases.

## Legalese

Files: `*`  
Copyright:  
 © 1993-1994, James R. Dose  
 © 1993-1996, Id Software, Inc.  
 © 1993-2008, Raven Software  
 © 1994-1995, Apogee Software, Ltd.  
 © 2002-2015, Steven Fuller, Ryan C. Gordon, John Hall, Dan Olson  
 © 2005-2018, Simon Howard  
 © 2006-2026, Fabian Greffrath  
 © 2023-2025, erysdren  
License: [GPL-2.0+](https://www.gnu.org/licenses/old-licenses/gpl-2.0.html)

Files: `rott/vgatext.*`  
Copyright:  
 © 2024, erysdren  
License: [MIT](https://opensource.org/licenses/MIT)

Files: `rott/vgafont.h`  
Copyright:  
 © 2025 Zokum  
License: [CC-BY-SA-4.0](https://creativecommons.org/licenses/by-sa/4.0/)

The web version contains [libADLMIDI](https://github.com/Wohlstand/libADLMIDI),
which makes it [GPL-3.0+](https://www.gnu.org/licenses/gpl-3.0.html) as a whole.
`web/build.sh` adds the texts of the licenses.
