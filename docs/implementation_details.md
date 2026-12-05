# Implementation details

[← Back to the README](../README.md)

How the firmware is built and laid out, and how to add your own theme. To build a clock, start with the [Instructables guide](https://www.instructables.com/ESP32-Flip-Clock-With-Touchscreen-Checkpoint-Clock/). The UI also builds for the desktop with SDL2, so **you can develop themes without the hardware**.

- [Building from source](#building-from-source)
- [Add a theme](#add-a-theme)
- [Project layout](#project-layout)
- [Generated assets](#generated-assets)

## Building from source

Most people should use the [web flasher](https://ryanch.github.io/esp32_bin_loader/index.html). This section is for building and flashing the firmware yourself.

You need [PlatformIO](https://platformio.org/install): the CLI, or the VS Code extension (open this folder in VS Code and use the PlatformIO toolbar).

### On the device

```sh
pio run -e WT32-SC01-PLUS -t upload
pio device monitor
```

After uploading, the device may not restart by itself (a known ESP32 library bug). Reset it manually.

### Publishing to the web flasher

```sh
python3 tools/publish_web_flasher.py
```

This builds the firmware and copies the images, with the flash offsets PlatformIO reports, into the web flasher repo (`--flasher-dir` if it isn't in the default location). Test the flasher, then commit and push that repo. The build includes any uncommitted changes.

### On the desktop (SDL2)

```sh
brew install sdl2          # macOS; install SDL2 dev packages elsewhere
./build_and_run_local.sh
```

Desktop-only environment variables:

- `CHECKPOINT_THEME=blocks ./build_and_run_local.sh` starts in a given theme (`checkpoint`, `blocks`, `rocks`, `cheese`, `fractal`).
- `TEST_ALARM=1 ./build_and_run_local.sh` makes every timer choice go off 15 s after it's picked.
- `NOTIFY_DEMO=1 ./build_and_run_local.sh` starts with six sample notifications.

The desktop build has no MQTT client: each line typed into the terminal (or piped in) arrives as a notification, e.g. `3 Standup moved to 10:30`.

On the desktop, settings are kept in memory only, and the network and NTP use the host's network.

### Regenerating the demo GIFs

The animations in `docs/images/` are recorded from the desktop UI. The `native_demo` environment is a headless build (`src/demo/`) that runs on a virtual clock with pretend WiFi, plays scripted notifications, taps and key presses, and writes every frame. [`tools/demo/make_demo.py`](../tools/demo/make_demo.py) holds the storyboard (times, theme order, texts), records it and encodes `docs/images/demo.gif`, plus an MP4 in `temp/demo/`. [`tools/demo/make_wifi_video.py`](../tools/demo/make_wifi_video.py) does the same for the WiFi setup walkthrough, [`docs/images/wifi_setup.gif`](images/wifi_setup.gif).

```sh
brew install sdl2 ffmpeg gifsicle
python3 -m venv temp/demo-venv && temp/demo-venv/bin/pip install pillow
temp/demo-venv/bin/python tools/demo/make_demo.py
temp/demo-venv/bin/python tools/demo/make_wifi_video.py
```

## Add a theme

A theme is one folder under `src/themes/` with three screens (Clock, Calendar and Timer, each a `screen_ops`) and a `theme_palette` that colours the shared screens (settings, timer selection, notifications). The interface is in `src/themes/theme.h`.

The quickest start is to copy the default theme and change it:

1. **Copy** `src/themes/checkpoint/` to `src/themes/mytheme/`, then rename the files and the `checkpoint_*` symbols in it to `mytheme_*`.
2. **Name it**: in `mytheme_theme.cpp`, set the id (saved in settings, e.g. `"mytheme"`) and the display name shown in Settings, and adjust the palette colours.
3. **Register it**: include `themes/mytheme/mytheme_theme.h` in `src/themes/theme.cpp` and add `&mytheme_theme` to the **end** of `themes[]`. The first entry is the default.

Then run it on your desktop:

```sh
CHECKPOINT_THEME=mytheme ./build_and_run_local.sh
```

From there, change the clock screen however you like. The existing themes show a range of approaches:

- `checkpoint/`: the default flip clock.
- `blocks/`: characters in a 5×7 block font, rebuilt by falling pieces placed by a small AI.
- `rocks/`: sandstone-shard 7/14-segment characters; a drill ship shoots segments off to change them.
- `cheese/`: dot-matrix cheese wedges in a brick maze; a BFS-steered mouse eats them while cats hunt it.
- `fractal/`: characters made of triangles that fold and unfold into the next character, over a tiled teal-and-orange hexagon background.

On the device, picking a theme in Settings and pressing Apply saves it to NVS and restarts. The theme is read once at boot.

Made a theme? Open a pull request and it can ship to everyone through the web flasher.

## Project layout

```
src/
  main.cpp, main_sdl.cpp   entry points (ESP32 / SDL)
  app.cpp                  app setup and the 50 ms tick
  core/                    state machine, clock, countdown, settings, sound, network, NTP, brightness
  platform/                ESP32 vs. SDL backends for audio, network, NTP and MQTT
  screens/                 shared screens: timer selection, settings, WiFi and MQTT config, notifications; UI helpers
  themes/                  one folder per theme, plus theme.cpp (the theme list)
  widgets/                 flip card, cube transition and the unread-notifications dot
  assets/                  generated fonts, glyphs, icons, sprites, songs
tools/                     Python generators for the assets, fonts and MIDI sources
3d_printer_models/         OpenSCAD source for the case (see hardware.md)
docs/                      these docs and the notifications preview page (GitHub Pages)
```

Key pieces:

- **State machine** (`core/app_state.*`): navigation lives in `next_state()`, cube directions in `routes[]`, and screens are registered in the `screens[]` table. Timer expiry and screen timeouts are checked in `app_state_poll()`.
- **Time** (`core/clock_time.*`): a UTC base anchored to the LVGL tick. It starts from the system time if set, otherwise from build time, until NTP syncs (at startup and every 12 hours). `CLOCK_DEMO_SPEED` fast-forwards it for testing.
- **Wake alarm** (`core/alarm.*`, `screens/alarm_screen.*`): checked once a second; it fires when the clock enters the set minute and rings on the themed Timer Display. A clock correction that jumps past that minute skips it. The desktop build doesn't keep it between runs.
- **Sound** (`core/sound.*`): a small synth with 8 sine voices and a piano-like envelope that plays a note list. No audio files or SD card needed.
- **Settings** (`core/settings.*`): cached in memory, written to NVS on change. The WiFi and MQTT passwords are kept private to the network and MQTT modules.
- **Notifications** (`core/notifications.*`, `core/mqtt.*`): a newest-first array of 16 in PSRAM (lost on restart), touched only on the LVGL thread. The esp-mqtt client runs on its own task and only copies payloads into a FreeRTOS queue, which a 200 ms LVGL timer drains (never waiting). (Re)starting the client runs on a separate worker task, so a slow broker can't stall the UI. Screens redraw when `notifications_revision()` changes. Message format: [notifications.md](notifications.md).
- **Transitions** (`widgets/cube_transition.*`): the 3D cube rotation between screens.

## Generated assets

The files in `src/assets/` are generated and committed. Regenerate them with:

| Script | Output | Needs |
| --- | --- | --- |
| `tools/gen_digit_glyphs.py` | digit, month and letter bitmaps, Oswald LVGL fonts | Pillow |
| `tools/gen_icons.py` | icons | Pillow |
| `tools/gen_notify_icons.py` | `notify_icons.c` from `tools/notify_icons/*.png` | Pillow |
| `tools/gen_cheese_sprites.py` | `cheese_sprites.c` | none |
| `tools/gen_fractal_bg.py` | `fractal_bg.c` | Pillow |
| `tools/gen_songs.py` | `song_*.c` from `tools/songs/*.mid` | none |

New songs must be appended to the end of the list in `gen_songs.py`, because the saved setting is an index into it.
