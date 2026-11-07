# Checkpoint Clock

A touchscreen flip clock, calendar and countdown timer for the **WT32-SC01-PLUS** (ESP32-S3, 480×320 parallel display), built with [LVGL](https://lvgl.io) 8 and [LovyanGFX](https://github.com/lovyan03/LovyanGFX). The same UI also builds for the desktop with SDL2, so you can develop without the hardware.

## Features

- **Clock** with software-rendered flip cards. The time is synced over WiFi via NTP at startup and every 12 hours, with timezone and DST settings.
- **Calendar** screen, shown on a right touch and automatically at each quarter hour.
- **Countdown timer** with three one-touch choices (the next :00/:30 marks). When it expires, an alarm plays a song through the speaker.
- **Alarm songs** synthesised on the device (no audio files or SD card needed): Turkish March, Für Elise, The Entertainer, Minute Waltz, Moonlight Sonata 3rd mvt. and Mozart K. 545.
- **Five themes**: `checkpoint` (default flip clock), `blocks` (falling blocks), `rocks` (drill ship in a rock field), `cheese` (Cheese Chase, a cat-and-mouse maze) and `fractal` (folding triangles).
- **Notifications** pushed over MQTT (e.g. from Home Assistant): a red dot on the clock when there are unread ones, a paginated list and a detail view with Delete. Up to four corner statuses show their icon (and a short label) in a corner of the clock face. The last 16 are kept in memory (lost on restart).
- **Settings** for theme, day/night brightness and night hours, alarm volume and song, 12/24 h, DST, timezone, WiFi and the MQTT broker. Settings persist in NVS.
- 3D cube-rotation transition between screens.

## Using it

| Screen | Touch |
| --- | --- |
| Clock | left: timer selection; right: calendar; red dot at the top (when shown): notifications; a corner icon: that notification |
| Notifications | tap a row to read it; arrows: pages; Back: where you came from (marks the ones you saw as read) |
| Notification | Delete removes it; Back: the list |
| Calendar | any touch (or after 60 s): back to clock |
| Timer selection | pick a time to start the countdown; X: back; gear: settings; speech bubble: notifications |
| Countdown | cancel to return to the clock |
| Alarm | touch to stop; otherwise it plays the song twice, then returns to the clock |

Settings are reached from the timer selection screen (gear icon). Picking a theme and pressing Apply saves it and restarts the device.

The notification screens return to the clock after two minutes without a touch.

## Notifications (MQTT)

The clock subscribes to one MQTT topic and shows each message published to it as a notification. Set the broker in Settings → Notifications → Configure: host, port (default 1883), topic (default `checkpoint/notify`) and, if the broker needs a login (Home Assistant's Mosquitto add-on does by default), username and password. An empty host turns notifications off.

Message format: a single digit for the icon, a space, then the text (up to 100 characters; longer text is cut off). A message without the leading digit uses the bell icon.

```
2 Your package has shipped
```

| Code | Icon | Label | Code | Icon | Label |
| --- | --- | --- | --- | --- | --- |
| 0 | bell | Alert | 5 | phone | Phone |
| 1 | message | Message | 6 | lock | Security |
| 2 | mail | Mail | 7 | wifi | Network |
| 3 | calendar | Calendar | 8 | battery | Battery |
| 4 | package | Delivery | 9 | cloud | Weather |

### Corner statuses

For up to four at-a-glance statuses, put a corner number in brackets after the icon digit, and optionally a 1–2 character label in parentheses:

```
4[0](23) 23 packages at front door
0[1](?) Error on printer
3[2](No) There is a no vote.
8[3] Garage sensor battery is low
```

Corners: `0` top left, `1` top right, `2` bottom right, `3` bottom left. The clock face shows just the icon in that corner on a black box, with the label (if any) on a white chip at the box's inner corner. The label only appears on the clock face, and only with a corner (`4(23) text` is a plain notification).

- Corner notifications are also in the notifications list. Tapping the corner icon opens the notification, and Back or Delete returns to the clock. The icon goes away once the notification is opened or deleted. Just seeing it in the list doesn't clear it.
- A new message for a corner replaces the previous one for that corner (the old one is deleted).
- A corner with no text clears it: `0[1]` deletes whatever corner 1 shows.
- The red dot is only for notifications without a corner. If every unread notification is a corner status, there's no dot.

### Icon colours

A colour letter in the brackets colours the icon on the clock face, the list and the detail view: after the corner (`0[1r](?) Error on printer`), or on its own for a normal notification (`8[o] Smoke detector battery is low`).

| Letter | Colour | Letter | Colour |
| --- | --- | --- | --- |
| r | red | b | blue |
| o | orange | p | purple |
| y | yellow | w | white |
| g | green | | |

Without a letter, corner icons are white and the list and detail view use the theme's colour. An unknown letter makes the whole message plain text, like any malformed prefix.

The fonts are ASCII only: curly quotes, dashes and ellipses are converted, newlines become spaces and other characters (emoji, accents) are dropped.

Publish with `retain: false`. The clock ignores retained messages, because the broker replays them on every reconnect. For example, a Home Assistant action:

```yaml
action: mqtt.publish
data:
  topic: checkpoint/notify
  payload: "0 Front door opened"
  retain: false
```

From a shell: `mosquitto_pub -h <broker> -u <user> -P <password> -t checkpoint/notify -m "1 Dinner at 7?"`.

To test without Home Assistant (needs `brew install mosquitto`):

```sh
tools/start_mqtt.sh                 # local broker; prints the Host/Port/Topic to enter on the clock
tools/send_test_message.sh          # a random sample notification
tools/send_test_message.sh 2 Your package has shipped
tools/send_test_message.sh --burst 40
```

Both scripts read `MQTT_PORT`, `MQTT_TOPIC`, `MQTT_USER` and `MQTT_PASS` (set a user and password on both to test a login), and `send_test_message.sh` also reads `MQTT_HOST` (default `localhost`).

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
- `NOTIFY_DEMO=1 ./build_and_run_local.sh` starts with six sample notifications.

The desktop build has no MQTT client: each line typed into the terminal (or piped in) arrives as a notification, e.g. `3 Standup moved to 10:30`.

On the desktop, settings are kept in memory only, and the network and NTP use the host's network.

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
```

Key pieces:

- **State machine** (`core/app_state.*`): navigation lives in `next_state()`, cube directions in `routes[]`, and screens are registered in the `screens[]` table. Timer expiry and screen timeouts are checked in `app_state_poll()`.
- **Time** (`core/clock_time.*`): a UTC base anchored to the LVGL tick. It starts from the system time if set, otherwise from build time, until NTP syncs. `CLOCK_DEMO_SPEED` fast-forwards it for testing.
- **Sound** (`core/sound.*`): a small synth with 8 sine voices and a piano-like envelope that plays a note list.
- **Settings** (`core/settings.*`): cached in memory, written to NVS on change. The WiFi and MQTT passwords are kept private to the network and MQTT modules.
- **Notifications** (`core/notifications.*`, `core/mqtt.*`): a newest-first array of 16 in PSRAM, touched only on the LVGL thread. The esp-mqtt client runs on its own task and only copies payloads into a FreeRTOS queue, which a 200 ms LVGL timer drains (never waiting). (Re)starting the client runs on a separate worker task, so a slow broker can't stall the UI. Screens redraw when `notifications_revision()` changes.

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
| `tools/gen_notify_icons.py` | `notify_icons.c` from `tools/notify_icons/*.png` | Pillow |
| `tools/gen_cheese_sprites.py` | `cheese_sprites.c` | none |
| `tools/gen_fractal_bg.py` | `fractal_bg.c` | Pillow |
| `tools/gen_songs.py` | `song_*.c` from `tools/songs/*.mid` | none |

New songs must be appended to the end of the list in `gen_songs.py`, because the saved setting is an index into it.

## Credits and licences

- Started from the [WT32-SC01-PLUS-PLATFORMIO](https://github.com/fritsjan/WT32-SC01-PLUS-PLATFORMIO) template project, which provided the working PlatformIO + LovyanGFX + LVGL setup for this display.
- Font: Oswald (SIL OFL, in `tools/fonts/`).
- Songs are MIDI files from the [Mutopia Project](https://www.mutopiaproject.org). Turkish March, Für Elise, The Entertainer and the Minute Waltz are public domain. Moonlight Sonata 3rd movement (CC BY-SA 2.5) and Mozart K. 545 1st movement (CC BY-SA 3.0) keep their licences and credits in their generated files.
- Cheese Chase sprites are original pixel art.
- Notification icons were drawn for this project and are free to use (see `tools/notify_icons/LICENSE.txt`).
