# Hardware and case

[← Back to the README](../README.md)

For printing and assembly steps, follow the [Instructables guide](https://www.instructables.com/ESP32-Flip-Clock-With-Touchscreen-Checkpoint-Clock/).

- [Parts list](#parts-list)
- [The board](#the-board)
- [Speaker](#speaker)
- [Printing](#printing)
- [Remixing the case](#remixing-the-case)

## Parts list

| Part | Qty | Notes |
| --- | --- | --- |
| [WT32-SC01 Plus](https://www.robotshop.com/products/wt32-sc01-plus-esp32-development-board-w-35inch-lcd-ips-display-touch-screen) | 1 | See [The board](#the-board). |
| USB-C cable | 1 | Must carry data, for flashing. |
| PLA filament | | Case parts. |
| TPU filament and super glue | | Feet. |
| Flat-head screwdriver | 1 | For the printed screws. |
| *Optional:* [speaker](https://a.co/d/0begfntw) | 1 | See [Speaker](#speaker). |
| *Optional:* [JST 1.25 mm 2-pin speaker cable](https://a.co/d/0h1RgkAp) | 1 | Only if the speaker has a different plug, plus heat shrink or electrical tape for the joints. |
| *Optional:* Command strip or glue | | Holds the speaker in place. |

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
- **JST 1.25 mm 2-pin plug**, which fits the board's SPK port.
- **No larger than 80 × 40 × 15 mm**, so it fits the pocket under the base.

[This speaker](https://a.co/d/0begfntw) works well but has the wrong connector, so splice on a [JST 1.25 mm 2-pin cable](https://a.co/d/0h1RgkAp).

## Printing

[Download the print files from Printables](https://www.printables.com/model/1939575-esp32-flip-clock-with-touchscreen-checkpoint-clock). How to print them is covered in the [Instructables guide](https://www.instructables.com/ESP32-Flip-Clock-With-Touchscreen-Checkpoint-Clock/).

| Part | Qty | Material | `part` value in the `.scad` file |
| --- | --- | --- | --- |
| Base | 1 | PLA | `base` |
| Top | 1 | PLA | `top` |
| Big screw | 1 | PLA | `screw` |
| Speaker cover | 1 | PLA | `cover` |
| Small screws | 2 | PLA | `cover_screw` |
| Feet | 4 | TPU | `feet` |

The screen is held in the top part by friction ridges on the pocket walls.

Fit problems:

| Problem | Fix (in the `.scad` file) |
| --- | --- |
| Printed screws too tight or too loose | `thread_slop` (bigger = looser) |
| Screen too tight or rattles in its pocket | `fit_clear` (per-side clearance), `bump_h` (how far the friction ridges protrude) |
| Top part doesn't sit flush on the base | `seat_gap` |

## Remixing the case

The case is a single parametric [OpenSCAD](https://openscad.org) file: [`3d_printer_models/alarm_clock_case.scad`](../3d_printer_models/alarm_clock_case.scad). It's MIT licensed, so remix it, sell prints of it, or build something completely different around the board.

**Requires** the [BOSL2](https://github.com/BelfrySCAD/BOSL2) library (for the threads). Install it in your OpenSCAD libraries folder.

**Pick the part** with the `part` variable at the top, using the values in the [table above](#printing); `"assembly"` shows the case put together. `print_outer_wall = 0` prints just the back plate and bosses, which is a fast way to test the screen fit. `3d_printer_models/export_all.sh` exports every printable part to 3MF.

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
| `add_speaker_cavity`, `add_holes_for_feet` | Turn the speaker pocket or the foot pockets off |
| `vent_*` | Ventilation holes |

The file also has a zip-tie loop next to the cable hole in the back plate, which gives the USB cable some strain relief.

Made a remix? Post it on Printables as a remix of the original so others can find it.
