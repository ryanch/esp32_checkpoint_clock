# Hardware and case

[← Back to the README](../README.md)

- [The board](#the-board)
- [Speaker](#speaker)
- [Printing](#printing)
- [Remixing the case](#remixing-the-case)

## The board

**WT32-SC01 Plus** by Wireless-Tag: ESP32-S3, 8 MB flash, 2 MB PSRAM and a 3.5" 480×320 IPS capacitive touch display, with USB-C and a built-in speaker amplifier. [RobotShop](https://www.robotshop.com/products/wt32-sc01-plus-esp32-development-board-w-35inch-lcd-ips-display-touch-screen) carries it, as do AliExpress and other electronics sellers.

> Make sure it's the **Plus**. The original WT32-SC01 uses a different chip (ESP32, not S3) and a different display interface, so this firmware won't run on it.

Notes for developers:

- The display is driven over an 8-bit parallel bus. Some of its pins are numbered above 31, which TFT_eSPI can't drive, so this project uses [LovyanGFX](https://github.com/lovyan03/LovyanGFX).
- PlatformIO has no board definition for it. The closest is `um_tinys3` (see `platformio.ini`).
- Speaker: an NS4168 I2S amplifier on the **SPK** port (LRCK 35, BCLK 36, DOUT 37).

## Speaker

The speaker is optional. Without it, everything works except the alarm songs.

What to look for:

- **3 W, 4 Ω** (8 Ω also works, just quieter).
- **JST 1.25 mm 2-pin plug.** This is the one detail that matters: it's the plug that fits the board's SPK port.
- **No larger than 80 × 40 × 15 mm**, so it fits the pocket under the base.

*TODO: speaker link.*

They can be hard to find by name. These searches help: "*3W 4ohm speaker JST 1.25*", "*MX1.25 2P speaker*", "*micro JST 1.25 speaker ESP32*". Speakers sold as accessories for ESP32 display boards or small robot kits often have the right plug.

**Can't find one with the right plug?** Buy a pack of JST 1.25 mm 2-pin pigtail cables and splice or crimp one onto any small 4 Ω speaker. Polarity doesn't matter for a single speaker.

**Fitting it:** the speaker sits face-down in the pocket in the underside of the base. Its wire goes up through the hole in the pocket's ceiling, into the cable channel, and plugs into SPK with the USB cable (README step 3).

## Printing

- **Parts:** top, base and screw. [Download from Printables](TODO-printables-url). They're already oriented for printing.
- **Material:** PLA. **Settings:** your printer's defaults. *(TODO: confirm supports and infill.)*
- **Screen screws:** 2 × M2 × 12 mm. They pass through clearance holes in the back plate and thread into the screen's standoffs.

Fit problems:

| Problem | Fix (in the `.scad` file) |
| --- | --- |
| Printed screw too tight or too loose in the top part | `thread_slop` (bigger = looser) |
| Screen too tight or rattles in its pocket | `fit_clear` (per-side clearance) |
| Top part doesn't sit flush on the base | `seat_gap` |

## Remixing the case

The case is a single parametric [OpenSCAD](https://openscad.org) file: [`3d_printer_models/alarm_clock_case.scad`](../3d_printer_models/alarm_clock_case.scad). It's MIT licensed, so remix it, sell prints of it, or build something completely different around the board.

**Requires** the [BOSL2](https://github.com/BelfrySCAD/BOSL2) library (for the threads). Install it in your OpenSCAD libraries folder.

**Pick the part** with the `part` variable at the top: `"top"`, `"base"` and `"screw"` are in print orientation, and `"assembly"` shows them together. `print_outer_wall = 0` prints just the back plate and bosses, which is a fast way to test the screen fit.

Parameters are grouped into `/* [Section] */` blocks, so they show up as sliders in OpenSCAD's **Customizer** (Window → Customizer). The useful ones:

| Parameter | What it does |
| --- | --- |
| `tilt` | How far the screen leans back, in degrees (default 30) |
| `case_depth`, `back_w`, `back_h` | Overall size and shape of the base wedge |
| `side_extra` | Extra thickness on the left and right of the top part |
| `fit_clear`, `screen_w`, `screen_h`, `screen_thk` | The screen pocket. Change these to fit a different display |
| `boss_dx`, `boss_dz`, `boss_*_inset` | Where the screen's mounting standoffs are |
| `screw_d`, `screw_pitch`, `thread_slop` | The printed screw that holds the top to the base |
| `cable_d`, `cable_exit_x`, `cable_exit_z` | The USB cable path and where it leaves the back |
| `spk_w`, `spk_l`, `spk_h` | The speaker pocket under the base |
| `vent_*` | Ventilation holes |

The file also has a zip-tie loop next to the cable hole in the back plate, which gives the USB cable some strain relief.

Made a remix? Post it on Printables as a remix of the original so others can find it.
