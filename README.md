# Checkpoint Clock

**A touchscreen desk clock, timer and notification display. One ESP32 board and three printed parts, with no soldering.**

![Checkpoint Clock on a desk](docs/images/hero.jpg)

![The clock turning to the calendar, its five themes and a notification being opened](docs/images/demo.gif)

## What it does

- **Flip clock** with five animated themes to pick from on the device.
- **Calendar** at a tap, and automatically every quarter hour.
- **One-tap countdown timer** that ends with a song (if you add the optional speaker).
- **Wake alarm** at a set time, on the days of the week you choose.
- **Notifications** from your phone, Home Assistant or anything that speaks MQTT, shown as icons on the clock face.
- **Dims itself at night**, and keeps time over WiFi.

| ![Checkpoint](docs/images/theme_checkpoint.jpg) | ![Blocks](docs/images/theme_blocks.jpg) | ![Rocks](docs/images/theme_rocks.jpg) | ![Cheese Chase](docs/images/theme_cheese.jpg) | ![Fractal](docs/images/theme_fractal.jpg) |
| :-: | :-: | :-: | :-: | :-: |
| Checkpoint | Blocks | Rocks | Cheese Chase | Fractal |

---

## Build one

**About an hour of hands-on time. No soldering and no coding.**

![Everything you need](docs/images/bom.jpg)

### You'll need

| Part | Qty | Notes |
| --- | --- | --- |
| [WT32-SC01 **Plus** ESP32-S3 3.5" touch display](https://www.robotshop.com/products/wt32-sc01-plus-esp32-development-board-w-35inch-lcd-ips-display-touch-screen) | 1 | Any seller is fine, but it must be the **Plus**. The older WT32-SC01 (no "Plus") won't work. |
| USB-C cable and a 5 V USB power adapter | 1 | The cable has to carry data, for flashing. |
| M2 × 12 mm screws | 2 | They hold the screen in the case. |
| Printed parts: top, base, screw | 1 each | [Download from Printables](TODO-printables-url). |
| Small Phillips screwdriver | | Plus a flat-blade one, or a coin, for the printed screw. |
| *Optional:* 3 W, 4 Ω mini speaker with a **JST 1.25 mm 2-pin** plug | 1 | Only for the alarm songs. See [Optional: add sound](#optional-add-sound). |

### Step 1: Flash it (5 minutes)

Do this first, before printing anything, so you see it working right away.

1. Plug the board into your computer with the USB-C cable.
2. In Chrome or Edge, open the **[web flasher](https://ryanch.github.io/esp32_bin_loader/index.html)**, pick **Checkpoint Clock** and click **Connect & Flash**.
3. When the clock starts, tap the left side of the screen, then the **gear**. Under **WiFi Settings** tap **Configure** and enter your network, then set your **Timezone**.

![From the clock to Settings, entering the WiFi network and password, and connecting](docs/images/wifi_setup.gif)

![Flashing in the browser](docs/images/step1_flash.jpg)

*Prefer to build it yourself? See [Building from source](docs/implementation_details.md#building-from-source).*

### Step 2: Print the case

Get the three parts **from [Printables](TODO-printables-url)**: **top**, **base** and **screw**. They're already oriented for printing. Use **PLA** with your printer's default settings.

![The three printed parts](docs/images/step2_parts.jpg)

### Step 3: Assemble

> **Adding a speaker?** Read [Optional: add sound](#optional-add-sound) first. It adds two small steps.

1. **Feed the USB-C cable** in through the back of the base, then up through the large hole in the top part.
   ![Cable through the base and top](docs/images/step3_1_cable.jpg)
2. **Plug the cable** into the board.
   ![Cable plugged in](docs/images/step3_2_plug.jpg)
3. **Seat the screen** in the top part and fix it with the **2 × M2 screws** from the back.
   ![Screen screwed in](docs/images/step3_3_screws.jpg)
4. **Set the top on the base** and drive the printed screw in through the hole in the back of the base until it's snug.
   ![Top screwed to base](docs/images/step3_4_base.jpg)

Plug it in, and you're done.

![Finished clock](docs/images/done.jpg)

### Optional: add sound

The clock works fine without a speaker. Adding one lets the timer end with a song (Turkish March, Für Elise, The Entertainer and more, all generated on the device).

- **Speaker:** 3 W, 4 Ω, at most 80 × 40 × 15 mm, with a **JST 1.25 mm 2-pin** plug. *(TODO: speaker link.)* [More on choosing one](docs/hardware.md#speaker).
- **Before step 3.1:** put the speaker in the pocket under the base and route its wire up through the base, leaving the plug at the top.
- **In step 3.2:** also plug the speaker into the board's **SPK** port.

![Speaker in the base pocket](docs/images/speaker_pocket.jpg)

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

Once it's on your desk, there's more you can do with it:

- **📬 Send it notifications.** Package delivered, front door opened, printer done: one line from Home Assistant or a shell script puts an icon on the clock face. **[Notifications guide](docs/notifications.md)** · [Live preview](https://ryanch.github.io/esp32_checkpoint_clock/notifications_preview.html)
- **🎨 Design a theme.** Each theme is one folder with three screens, and you can run it on your desktop without the hardware. **[Add a theme](docs/implementation_details.md#add-a-theme)**
- **🛠️ Remix the case.** The case is parametric OpenSCAD: change the tilt, the fit, the speaker pocket, or design something else entirely. **[Hardware & case](docs/hardware.md)**

---

## License and credits

The code and the 3D model are **[MIT licensed](LICENSE)**, so do what you like with them. Pull requests and Printables remixes are welcome.

- Started from the [WT32-SC01-PLUS-PLATFORMIO](https://github.com/fritsjan/WT32-SC01-PLUS-PLATFORMIO) template project, which provided the working PlatformIO + LovyanGFX + LVGL setup for this display.
- Built with [LVGL](https://lvgl.io) 8 and [LovyanGFX](https://github.com/lovyan03/LovyanGFX).
- Font: Oswald (SIL OFL, in `tools/fonts/`).
- Songs are MIDI files from the [Mutopia Project](https://www.mutopiaproject.org). Turkish March, Für Elise, The Entertainer and the Minute Waltz are public domain. Moonlight Sonata 3rd movement (CC BY-SA 2.5) and Mozart K. 545 1st movement (CC BY-SA 3.0) keep their licences and credits in their generated files.
- Cheese Chase sprites are original pixel art.
- Notification icons were drawn for this project and are free to use (see `tools/notify_icons/LICENSE.txt`).
