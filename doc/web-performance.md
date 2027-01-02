# Performance, and comparison with the previous web version

Measured on Linux (Intel(R) Xeon(R) CPU E5645 @ 2.40GHz) with Thorium 159, from a local server, with the shareware data. "Previous" is the build of the `emscripten` branch, with SDL2, ASYNCIFY and recorded instruments for the music. "New" is the build of `web/build.sh`.

## Web: previous and new

| | Previous | New |
|---|---|---|
| Download, if the server compresses | 8.7 MB | 3.7 MB |
| Download, if it doesn't | 14.1 MB | 5.3 MB |
| of it WebAssembly / JavaScript of the game | 1746 / 90 kB | 2345 / 108 kB |
| Click to first picture | 1.62 s | 0.62 s |
| Longest time the browser was blocked while loading | 1340 ms | less than 50 ms |
| Pictures per second, menu | 19 | 35 |
| Main thread busy, menu | 14 % | 12 % |
| Pictures per second, first level | 35 | 35 |
| Main thread busy, first level | 27 % | 19 % |
| Main thread per picture, first level | 7.6 ms | 5.5 ms |
| WebAssembly memory | 101 MB | 67 MB |
| Music | recorded instruments (5.8 MB) | AdLib, calculated while it plays |
| Saved games and settings | lost | kept in the browser |
| Touch controls | none | yes |
| Waiting in the game's code | ASYNCIFY | JSPI |

With the processor slowed down to a sixth, like a slow phone:

| | Previous | New |
|---|---|---|
| Click to first picture | 7.8 s | 2.2 s |
| Longest time the browser was blocked while loading | 6816 ms | 314 ms |
| Pictures per second, first level | 21 | 34 |
| Main thread busy, first level | 68 % | 82 % |

The main thread is busier there because it shows more pictures. The music had no gaps.

The game advances in 35 steps per second, so more pictures per second wouldn't show anything new.

Both versions show the same scene:

![First level: previous version left, new version right](web/old-and-new.jpg)

![Touch controls, landscape and portrait](web/touch.jpg)

The AdLib emulator needs 5 to 6 % of the main thread's time, which is included above. It is the price for not having to download instruments.

## Benchmark

`bench LEVEL [TICS]` plays a level with a fixed time step and artificial input. On the web: `?arg=bench&arg=1&arg=700`. Drawing a picture in 640x400, without showing it, 700 tics, GCC, middle of three runs:

| Native, level | Before | After |
|---|---|---|
| 1 | 0.875 ms | 0.800 ms |
| 3 | 0.822 ms | 0.752 ms |
| 8 | 0.916 ms | 0.862 ms |

Showing a picture takes 1.53 ms natively, before and after. On the web it went from 2.9 to 0.7 ms, and drawing takes 1.2 ms.

The pictures and the state of the game are exactly the same before and after, and in the native and the web version, in all ten levels of the shareware version.

## What helped

- **Local copies of global variables in the drawing loops** (`rt_scale.c`, `rt_floor.c`). The compiler had to read them again for every pixel.
- **One table lookup from palette to screen** on the web, straight into the texture, instead of `SDL_BlitSurface()` (`modexlib.c`). On native it was 5 % slower than SDL, so it isn't used there.
- **Release is the default build type** now. Without a type, CMake didn't optimize at all.

## What didn't help, and was left out

- WebAssembly SIMD: no difference.
- `-Os` instead of `-O3` on the web: a download of 684 instead of 785 kB, which isn't much next to the data, and no difference in speed.
- Decoding sounds when they are used for the first time: all of them take just 60 ms.

## Saved games

Saves are kept packed in the browser's `localStorage`. The largest level needs 44,000 characters, so all 16 slots need 0.7 million at most. Chrome allows about 5 million per site. If one doesn't fit, the page says so and keeps the one that was there before.

## Not measured

Real phones (only the emulation of Thorium), other browsers, and the levels of the registered version.
