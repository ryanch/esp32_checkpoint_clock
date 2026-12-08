# Checkpoint Clock

**A touchscreen desk clock, timer and notification display. One ESP32 board and a few 3D printed parts.**

![The clock turning to the calendar, its five themes and a notification being opened](docs/images/demo.gif)

## What it does

- **Flip clock** with five animated themes to pick from on the device.
- **Calendar** at a tap, and automatically every quarter hour.
- **One-tap countdown timer** that ends with a song (if you add the optional speaker).
- **Wake alarm** at a set time, on the days of the week you choose.
- **Notifications** from your phone, Home Assistant or anything that speaks MQTT, shown as icons on the clock face.
- **Dims itself at night**, and keeps time over WiFi.

Themes: Checkpoint (default), Blocks, Rocks, Cheese Chase and Fractal.

---

## Build one

**[Follow the step-by-step guide on Instructables](https://www.instructables.com/ESP32-Flip-Clock-With-Touchscreen-Checkpoint-Clock/)**: flashing from your browser, printing, assembly and first-time setup. No soldering or coding needed.

- **[Web flasher](https://ryanch.github.io/esp32_bin_loader/index.html)**: pick **Checkpoint Clock** (Chrome or Edge).
- **[Print files on Printables](https://www.printables.com/model/1939575-esp32-flip-clock-with-touchscreen-checkpoint-clock)**
- **Building the firmware yourself?** See [Building from source](docs/implementation_details.md#building-from-source).

## Hardware

| Part | Notes |
| --- | --- |
| [WT32-SC01 **Plus**](https://www.robotshop.com/products/wt32-sc01-plus-esp32-development-board-w-35inch-lcd-ips-display-touch-screen) | ESP32-S3 with a 3.5" 480×320 touch display. The original WT32-SC01 (no "Plus") won't work. |
| USB-C cable | Must carry data, for flashing. |
| Printed case | Base, top, big screw, speaker cover, 2 small screws (PLA) and 4 feet (TPU). |
| *Optional:* speaker | 3 W, 4 Ω with a JST 1.25 mm 2-pin plug, for the timer and alarm songs. |

The full parts list, speaker options and case details are in **[Hardware & case](docs/hardware.md)**.

---

## Using it

| Screen | Touch |
| --- | --- |
| Clock | left: timer selection; right: calendar; red dot at the top (when shown): notifications; a corner icon: that notification |
| Notifications | tap a row to read it; arrows: pages; Back: where you came from (marks the ones you saw as read) |
| Notification | Delete removes it; Back: the list |
| Calendar | any touch (or after 60 s): back to clock |
| Timer selection | pick a time to start the countdown; X: back; gear: settings; bell: wake alarm; speech bubble: notifications |
| Wake alarm | + / - (hold to repeat): set the time; AM/PM (12 h mode); ON/OFF; day buttons: which days it rings; X: back |
| Countdown | cancel to return to the clock |
| Alarm | touch to stop; otherwise it plays the song twice, then returns to the clock. The wake alarm rings the same way from any screen, ending a running countdown |

Settings (gear icon on the timer selection screen) cover theme, day/night brightness and night hours, alarm volume and song, 12/24 h, DST, timezone, WiFi and notifications. Picking a theme and pressing Apply restarts the clock.

---

## Make it yours

- **📬 Send it notifications.** Package delivered, front door opened, printer done: one line from Home Assistant or a shell script puts an icon on the clock face over MQTT. **[Notifications guide](docs/notifications.md)** · [Live preview](https://ryanch.github.io/esp32_checkpoint_clock/notifications_preview.html)
- **🎨 Design a theme.** Each theme is one folder with three screens, and you can run it on your desktop without the hardware. **[Add a theme](docs/implementation_details.md#add-a-theme)**
- **🛠️ Remix the case.** The case is parametric OpenSCAD: change the tilt, the fit, the speaker pocket, or design something else entirely. **[Hardware & case](docs/hardware.md)**

---

## License and credits

The code and the 3D model are **[MIT licensed](LICENSE)** (except portions of the Blocks theme, see the license file), so do what you like with them. Pull requests and Printables remixes are welcome.

- Inspired by [Retro Game Clock](https://github.com/TechTalkies/Retro-Game-Clock) by TechTalkies, itself based on [SmallOLED-PCMonitor](https://github.com/Keralots/SmallOLED-PCMonitor) by Keralots, and uses some of its code.
- Started from the [WT32-SC01-PLUS-PLATFORMIO](https://github.com/fritsjan/WT32-SC01-PLUS-PLATFORMIO) template project, which provided the working PlatformIO + LovyanGFX + LVGL setup for this display.
- Built with [LVGL](https://lvgl.io) 8 and [LovyanGFX](https://github.com/lovyan03/LovyanGFX).
- Font: Oswald (SIL OFL, in `tools/fonts/`).
- Songs are MIDI files from the [Mutopia Project](https://www.mutopiaproject.org). Turkish March, Für Elise, The Entertainer and the Minute Waltz are public domain. Moonlight Sonata 3rd movement (CC BY-SA 2.5) and Mozart K. 545 1st movement (CC BY-SA 3.0) keep their licences and credits in their generated files.
- Cheese Chase sprites are original pixel art.
- Notification icons were drawn for this project and are free to use (see `tools/notify_icons/LICENSE.txt`).
