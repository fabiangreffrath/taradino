# Changelog

## Unreleased

Changes since the 20261220 release.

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

### Removed

- Joystick calibration, the second joystick port, the "Gamepad" mode and
  double-click bindings for gamepad buttons.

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
