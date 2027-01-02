# Changelog

## Unreleased

### Added

- Web version, with touch controls for phones, AdLib music, and saved games
  which are kept in the browser. See the README.
- New `bench` parameter which measures the speed of a level.

### Changed

- Drawing takes about 8 % less time.
- CMake builds the `Release` type if no type is given.
- `TARADINO_ASAN` also enables the Undefined Behavior Sanitizer with GCC and
  Clang.

### Fixed

- Loading a saved game of the shareware version failed if there were blades in
  the level.
- Menu entries were called with the wrong kind of function, which was harmless
  on most platforms.

## 2027.01.01

Changes since the 20261220 release.

### Added

- Sound effects are now mixed with OpenAL Soft, which is a new dependency.
- New "3D Audio" option for positional sound, and a "Headphones Mode" (HRTF)
  option which is available while 3D audio is enabled. Both are off by default.
- New "Pitch Shift" option, off by default.
- The side buttons of the mouse can be bound as `MB4` and `MB5`.

### Changed

- Gamepad support now uses the SDL gamepad API, with hot-plugging, twin-stick
  movement including analog strafing, and support for triggers. Devices
  without an SDL gamepad mapping, such as flight sticks, are no longer
  supported.
- All buttons and triggers except Start and the D-pad can be bound in the
  "Customize Gamepad" menu. Existing configurations may need "Gamepad Enabled"
  switched on in the options menu.
- "Adjust Threshold" is renamed to "Adjust Deadzone".
- The mouse keeps working while the gamepad is enabled.
- Keyboard input has been completely overhauled. Typed text and key names
  follow the current keyboard layout (ASCII characters only), while cheat codes
  are recognized by key position, as on a US keyboard.
- Mouse look is disabled during demo recording, demo playback and network
  games, because it would break synchronization.
- The configuration file is parsed more robustly and its entries may appear in
  any order. Obsolete entries are no longer written, so configuration files
  saved by this release are not meant to be used with older ones.
- Sound effects always use 16 channels. If all of them are busy, a sound which
  is already playing is restarted instead of being added once more.
- All sound effects are loaded at startup.
- The end screen uses the Hauge 8x18 font v1.6 by Zokum (CC-BY-SA-4.0) and is
  scaled by integer factors where this leaves only small borders.
- Updated application icon.
- SDL 3.4.0 or newer is required to build.

### Removed

- Joystick calibration, the second joystick port, the "Gamepad" mode and
  double-click bindings for gamepad buttons.
- The `nojoys` and `nomouse` parameters.
- The `NumVoices` configuration entry.

### Fixed

- Fix possible crashes caused by a stale player pointer while loading a
  savegame, by an auto-aim target carried over into the next level, and by an
  out-of-bounds access to `deathshapeoffset[]`.
- Fix out-of-bounds accesses to the song table when no music has been played,
  e.g. when saving a game or opening the jukebox.
- Heat seeking missiles handle static objects as targets correctly.
- The crosshair is only drawn in the in-game view (#152), and not after the
  player has died.
- Fix the position of the screen border effects, the width of the floor and
  ceiling clearing and the black frame in savegame preview pictures.
- Fix precaching of some actor sprites.
- Fix the handling of the Caps Lock and Num Lock keys, and of the screenshot
  key combinations.
- Short mouse clicks are no longer lost, and Ctrl+G reliably grabs and releases
  the mouse.
- Fix stereo reversal, music fades, music looping and looping VOC sound effects.
- Stale sound handles no longer affect sounds which have since taken over their
  channel.
- Missile fly sounds resume after pause, menu and automap.
- The music position is restored, and the correct music plays after loading a
  savegame.
- Closing the window now shuts down the game properly and saves the
  configuration.
- Reduce CPU load by no longer busy-waiting in idle loops.

## 2026.12.20

Changes since the 20261218 release.

### Added

- The new `datadir` parameter forces the game data directory instead of
  searching the default locations.

### Changed

- The `filertl` and `filertc` parameters are now evaluated in a simpler way. A
  file without a valid RTL/RTC header now aborts with an error instead of being
  silently ignored.

### Fixed

- Fix a severe rendering regression introduced in 2026.12.18, where wall columns
  without a primary wall texture were skipped entirely in `DrawWallPost`, so
  that parts of some walls were no longer drawn (#151). Only the missing
  texture is skipped now.
- Shareware demos can be played back again when running the registered version.
  The shorter shareware demo header is converted on the fly and the levels are
  loaded from `huntbgin.rtl`, if it is found in the data directory.
- The episodes found in the data directory are no longer added to the episode
  menu when a custom level file is given with `filertl`.

## 2026.12.18

Changes since the 20261129 release.

### Changed

- Ported from SDL2 to SDL3.
- Replaced the SDL_mixer dependency by an own sound effect mixer on top of the
  SDL audio stream API. Sound effects are now decoded with libsndfile, and MIDI
  music is synthesized with FluidSynth directly. Soundfonts are still looked up
  via the `SDL_SOUNDFONTS` environment variable, the `soundfont` configuration
  parameter and the usual system directories. If none is found, the game falls
  back to libADLMIDI, if available. On Windows, the system DLS file `gm.dls`
  is used as a last resort.
- The libADLMIDI backend supports pausing, resuming and fading out music.
- The desktop file is renamed to `io.github.fabiangreffrath.taradino.desktop`
  and now sets `StartupWMClass`.
- The code is now compiled as C11, and the CMake policy range is declared as
  `3.10...3.15`.

### Added

- An AppStream metainfo file is now installed alongside the desktop file.
- The pause key can be remapped in the "Customize Keyboard" menu. It is stored as
  a new `Pause` entry at the end of the configuration file, so existing
  configuration files remain valid.

### Fixed

- When the game is paused and the menu is left again, the level music is
  restored and resumes with the game, instead of the menu music staying.
- The boss screen is now only shown on levels that have a known boss, instead of
  on every level except level 30.
- Fix a possible crash in `DrawTransformedPlanes` when no visible object is left
  to draw, and in `DrawWallPost` for columns without a wall texture.
- Reject illegal message numbers in `CP_DisplayMsg` with an error instead of
  using an uninitialized picture.
- Fix an MSVC compiler warning about the `think` function pointer type and some
  more compiler warnings.

## 2026.11.29

Changes since the 20251222 release.

### Added

- A single executable now handles both the shareware and the registered
  version of the game. The version is detected at runtime: `darkwar.wad` is
  preferred, `huntbgin.wad` is used as a fallback. A shareware session is
  marked in the version string.

### Changed

- The game now renders at 640x400 (aspect ratio corrected) instead of 640x480,
  and the user interface is scaled accordingly, including the status bar,
  messages, LED progress bars and the crosshair. The `resolution` parameter
  accepts `320x200` and `640x400` now.
- Use the DOSBox OPL3 emulator with two chips and the DMXOPL bank for music
  synthesis with libADLMIDI. Also, get back to a linear music volume scale,
  matched against `SDL2_Mixer` with the FluidSynth backend. And implement
  soft clipping instead of clamping at `SHRT_MIN/_MAX`.
- The quit sound now blends into the end screen.
- New application icon in PNG format, replacing the old SVG and XPM icons.
- Removed the `TARADINO_SHAREWARE` and `TARADINO_SUFFIX` CMake options, as
  they are no longer needed. The `version.h` header is no longer generated.
- Removed all private header files and cleaned up the shareware-specific
  code paths.
- Desktop file and manual page are now plain files instead of templates and
  are installed from the source tree.
- The code is now compiled with `-Wundef`.
- Removed cppcheck from the CI.

### Fixed

- Fix a crash when toggling mouselook in the extended options menu while no
  game is running.
- Fix joystick buttons for joysticks whose instance ID differs from their
  device index, e.g. after re-plugging a gamepad. (@WindyCityJess)
- Avoid type-punned reads of lump names and packet CRCs, which violated
  strict aliasing rules. (@WindyCityJess)
- Include `<limits.h>` in `adlmusic.c`.
- Fix some `unused-but-set-variable` compiler warnings.
