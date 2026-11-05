# Checkpoint Clock

A touchscreen flip clock, calendar and countdown timer for the **WT32-SC01-PLUS** (ESP32-S3, 480×320 parallel display), built with [LVGL](https://lvgl.io) 8 and [LovyanGFX](https://github.com/lovyan03/LovyanGFX). The same UI also builds for the desktop with SDL2, so you can develop without the hardware.

## Features

- **Clock** with software-rendered flip cards. The time is synced over WiFi via NTP at startup and every 12 hours, with timezone and DST settings.
- **Calendar** screen, shown on a right touch and automatically at each quarter hour.
- **Countdown timer** with three one-touch choices (the next :00/:30 marks). When it expires, an alarm plays a song through the speaker.
- **Alarm songs** synthesised on the device (no audio files or SD card needed): Turkish March, Für Elise, The Entertainer, Minute Waltz, Moonlight Sonata 3rd mvt. and Mozart K. 545.
- **Five themes**: `checkpoint` (default flip clock), `blocks` (falling blocks), `rocks` (drill ship in a rock field), `cheese` (Cheese Chase, a cat-and-mouse maze) and `fractal` (folding triangles).
- **Settings** for theme, day/night brightness and night hours, alarm volume and song, 12/24 h, DST, timezone and WiFi. Settings persist in NVS.
- 3D cube-rotation transition between screens.

## Using it

| Screen | Touch |
| --- | --- |
| Clock | left: timer selection; right: calendar |
| Calendar | any touch (or after 60 s): back to clock |
| Timer selection | pick a time to start the countdown; X: back; gear: settings |
| Countdown | cancel to return to the clock |
| Alarm | touch to stop; otherwise it plays the song twice, then returns to the clock |

Settings are reached from the timer selection screen (gear icon). Picking a theme and pressing Apply saves it and restarts the device.

## Hardware

- WT32-SC01-PLUS by Wireless-Tag: ESP32-S3, 8 MB flash, 2 MB PSRAM, 480×320 capacitive touch display.
- Speaker: NS4168 I2S amp on the speaker port (LRCK 35, BCLK 36, DOUT 37).

The display uses some pins numbered above 31, which TFT_eSPI can't drive. That's why this project uses LovyanGFX. In PlatformIO the closest board definition is `um_tinys3`; see `platformio.ini`.

## Building

Requires [PlatformIO](https://platformio.org/install) (CLI or the VS Code extension).

### On the device

```sh
pio run -e WT32-SC01-PLUS -t upload
pio device monitor
```

After uploading, the device may not restart by itself (a known ESP32 library bug). Reset it manually.

### On the desktop (SDL2)

```sh
brew install sdl2          # macOS; install SDL2 dev packages elsewhere
./build_and_run_local.sh
```

Desktop-only environment variables:

- `CHECKPOINT_THEME=blocks ./build_and_run_local.sh` starts in a given theme (`checkpoint`, `blocks`, `rocks`, `cheese`, `fractal`).
- `TEST_ALARM=1 ./build_and_run_local.sh` makes every timer choice go off 15 s after it's picked.

On the desktop, settings are kept in memory only, and the network and NTP use the host's network.

## Project layout

```
src/
  main.cpp, main_sdl.cpp   entry points (ESP32 / SDL)
  app.cpp                  app setup and the 50 ms tick
  core/                    state machine, clock, countdown, settings, sound, network, NTP, brightness
  platform/                ESP32 vs. SDL backends for audio, network and NTP
  screens/                 shared screens: timer selection, settings, WiFi config; UI helpers
  themes/                  one folder per theme, plus theme.cpp (the theme list)
  widgets/                 flip card and cube transition
  assets/                  generated fonts, glyphs, icons, sprites, songs
tools/                     Python generators for the assets, fonts and MIDI sources
```

Key pieces:

- **State machine** (`core/app_state.*`): navigation lives in `next_state()`, cube directions in `routes[]`, and screens are registered in the `screens[]` table. Timer expiry and screen timeouts are checked in `app_state_poll()`.
- **Time** (`core/clock_time.*`): a UTC base anchored to the LVGL tick. It starts from the system time if set, otherwise from build time, until NTP syncs. `CLOCK_DEMO_SPEED` fast-forwards it for testing.
- **Sound** (`core/sound.*`): a small synth with 8 sine voices and a piano-like envelope that plays a note list.
- **Settings** (`core/settings.*`): cached in memory, written to NVS on change. The WiFi password is kept private to the network module.

### Themes

Each theme provides a Clock, Calendar and Timer screen (`screen_ops`) and a `theme_palette` that colours the shared screens. The theme id is saved in NVS and read at boot.

- `checkpoint/`: the default flip clock.
- `blocks/`: characters in a 5×7 block font, rebuilt by falling pieces placed by a small AI.
- `rocks/`: sandstone-shard 7/14-segment characters; a drill ship shoots segments off to change them.
- `cheese/`: dot-matrix cheese wedges in a brick maze; a BFS-steered mouse eats them while cats hunt it.- `fractal/`: characters made of triangles that fold and unfold into the next character, over a tiled teal-and-orange hexagon background.

To add a theme, write its palette and three screens and list it in `themes[]` in `src/themes/theme.cpp`.

### Generated assets

The files in `src/assets/` are generated and committed. Regenerate them with:

| Script | Output | Needs |
| --- | --- | --- |
| `tools/gen_digit_glyphs.py` | digit, month and letter bitmaps, Oswald LVGL fonts | Pillow |
| `tools/gen_icons.py` | icons | Pillow |
| `tools/gen_cheese_sprites.py` | `cheese_sprites.c` | none |
| `tools/gen_fractal_bg.py` | `fractal_bg.c` | Pillow |
| `tools/gen_songs.py` | `song_*.c` from `tools/songs/*.mid` | none |

New songs must be appended to the end of the list in `gen_songs.py`, because the saved setting is an index into it.

## Credits and licences

- Started from the [WT32-SC01-PLUS-PLATFORMIO](https://github.com/fritsjan/WT32-SC01-PLUS-PLATFORMIO) template project, which provided the working PlatformIO + LovyanGFX + LVGL setup for this display.
- Font: Oswald (SIL OFL, in `tools/fonts/`).
- Songs are MIDI files from the [Mutopia Project](https://www.mutopiaproject.org). Turkish March, Für Elise, The Entertainer and the Minute Waltz are public domain. Moonlight Sonata 3rd movement (CC BY-SA 2.5) and Mozart K. 545 1st movement (CC BY-SA 3.0) keep their licences and credits in their generated files.
- Cheese Chase sprites are original pixel art.
