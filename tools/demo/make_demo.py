#!/usr/bin/env python3
"""Records the demo animation from the desktop UI and encodes it.

Builds the headless recorder (the native_demo PlatformIO environment), records each
segment of the storyboard below, adds the title cards and the touch marker, and writes
docs/images/demo.gif plus temp/demo/demo.mp4.

Needs SDL2, ffmpeg, gifsicle and Pillow:
    brew install sdl2 ffmpeg gifsicle
    python3 -m venv temp/demo-venv && temp/demo-venv/bin/pip install pillow
    temp/demo-venv/bin/python tools/demo/make_demo.py
"""
import argparse
import os
import shutil
import subprocess
import sys
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont, ImageStat

ROOT = Path(__file__).resolve().parents[2]
WORK = ROOT / "temp" / "demo"
PROGRAM = ROOT / ".pio" / "build" / "native_demo" / "program"
FONT = ROOT / "tools" / "fonts" / "Oswald[wght].ttf"
GIF = ROOT / "docs" / "images" / "demo.gif"
MP4 = WORK / "demo.mp4"

SIZE = (480, 320)
FPS = 20  # a GIF frame lasts a whole number of 1/100 s, so keep 100 / FPS whole
MAX_GIF_BYTES = 10 * 1000 * 1000

# Each theme and when its recording starts, so that its change from 10:49 to 10:50 falls
# inside the clip: they start on the new digits at different times, and take different
# lengths of time to build them.
THEMES = [
    ("checkpoint", "10:49:57"),
    ("blocks", "10:49:52"),
    ("rocks", "10:49:54"),
    ("cheese", "10:50:01"),
    ("fractal", "10:49:57"),
]
THEME_SECONDS = 5

NOTIFICATION = "4[1g](1) Your package has arrived at the front door"
NOTIFY_AT = 0.5  # the clock face picks it up at the next whole second
TAP_AT = 4.0
TAP_POS = (442, 38)  # centre of the top-right corner icon

# Title cards: the title, one string per line, and an optional smaller line under it.
NAME_CARD = (["Checkpoint Clock"], None)
THEMES_CARD = (["Pick your theme"], f"{len(THEMES)} animated clock faces")
NOTIFY_CARD = (["Supports MQTT", "Notifications"], None)
TITLE_SECONDS = 3.0
FADE_SECONDS = 0.35
ACCENT = (245, 217, 10)


def build():
    pio = shutil.which("pio") or str(Path.home() / ".platformio" / "penv" / "bin" / "pio")
    subprocess.run([pio, "run", "-s", "-e", "native_demo"], cwd=ROOT, check=True)


def record(name, theme, start, seconds, extra=()):
    """Runs the recorder for one segment and returns its frames."""
    out = WORK / "segments" / name
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    env = {k: v for k, v in os.environ.items() if k not in ("NOTIFY_DEMO", "TEST_ALARM")}
    env["CHECKPOINT_THEME"] = theme
    args = [str(PROGRAM), "--out", str(out), "--start", start, "--duration", str(seconds),
            "--fps", str(FPS), *extra]
    # stdin is closed off: the desktop build takes lines typed there as notifications.
    run = subprocess.run(args, env=env, stdin=subprocess.DEVNULL, capture_output=True, text=True)
    (WORK / "segments" / f"{name}.log").write_text(run.stdout + run.stderr)
    if run.returncode:
        sys.exit(f"recording {name} failed:\n{run.stdout}{run.stderr}")
    print(f"recorded {name}")
    return [Image.open(p).convert("RGB") for p in sorted(out.glob("frame_*.ppm"))]


def title_font(size, weight):
    font = ImageFont.truetype(str(FONT), size)
    font.set_variation_by_axes([weight])
    return font


def title_card(lines, subtitle=None):
    """White capitals over an accent bar (and the subtitle), centred on black."""
    card = Image.new("RGB", SIZE, "black")
    draw = ImageDraw.Draw(card)
    mid = SIZE[0] // 2
    line_h, bar_gap, bar_h, sub_h = 66, 12, 5, 62
    height = len(lines) * line_h + bar_gap + bar_h + (sub_h if subtitle else 0)
    y = (SIZE[1] - height) // 2
    for line in lines:
        draw.text((mid, y + line_h // 2), line.upper(), font=title_font(54, 700), fill="white",
                  anchor="mm")
        y += line_h
    y += bar_gap
    draw.rounded_rectangle((mid - 45, y, mid + 45, y + bar_h), radius=2, fill=ACCENT)
    if subtitle:
        draw.text((mid, y + 42), subtitle, font=title_font(28, 400), fill=(190, 190, 190),
                  anchor="mm")
    return card


def title_segment(content):
    """A title card that fades in from black, holds, and fades out again."""
    card = title_card(*content)
    n = round(FADE_SECONDS * FPS)
    hold = round(TITLE_SECONDS * FPS) - 2 * n
    return fade(card, n, True) + [card] * hold + fade(card, n, False)


def fade(image, count, fade_in):
    black = Image.new("RGB", SIZE, "black")
    steps = [(i + 1) / (count + 1) for i in range(count)]
    return [Image.blend(black, image, a if fade_in else 1 - a) for a in steps]


def add_tap(frames, at, pos, quick=False):
    """Draws a finger-sized translucent circle that lands at `at` s, then ripples out.

    `quick` is the smaller, shorter one for typing, where taps follow closely.
    """
    lead, hold, ripple = (0.1, 0.15, 0.15) if quick else (0.35, 0.15, 0.4)
    size = 0.7 if quick else 1
    scale = 4  # drawn large and scaled down, for smooth edges
    # White, or dark where it lands on something too light for white to show.
    spot = frames[min(round(at * FPS), len(frames) - 1)].crop(
        (pos[0] - 20, pos[1] - 20, pos[0] + 20, pos[1] + 20))
    ink = (40, 40, 40) if ImageStat.Stat(spot.convert("L")).mean[0] > 170 else (255, 255, 255)
    for i, frame in enumerate(frames):
        t = i / FPS - at
        if not -lead <= t < hold + ripple:
            continue
        layer = Image.new("RGBA", (SIZE[0] * scale, SIZE[1] * scale), (0, 0, 0, 0))
        draw = ImageDraw.Draw(layer)

        def circle(radius, fill, outline, width):
            radius *= size
            box = [(pos[0] - radius) * scale, (pos[1] - radius) * scale,
                   (pos[0] + radius) * scale, (pos[1] + radius) * scale]
            draw.ellipse(box, fill=fill, outline=outline, width=width * scale)

        if t < 0:  # approaching: shrinks onto the target while appearing
            near = 1 + t / lead
            circle(24 + 14 * (1 - near), (*ink, int(110 * near)), (*ink, int(230 * near)), 2)
        elif t < hold:  # pressed
            circle(21, (*ink, 170 if ink == (255, 255, 255) else 90), (*ink, 255), 3)
        else:
            gone = (t - hold) / ripple
            circle(21 + 34 * gone, None, (*ink, int(230 * (1 - gone))), 3)
        layer = layer.resize(SIZE, Image.LANCZOS)
        frames[i] = Image.alpha_composite(frame.convert("RGBA"), layer).convert("RGB")


def storyboard():
    n = round(FADE_SECONDS * FPS)

    quarter = record("quarter", "checkpoint", "10:44:55", 11)
    themes = []
    for theme, start in THEMES:
        themes += record(f"theme_{theme}", theme, start, THEME_SECONDS)
    notify = record("notification", "checkpoint", "10:51:20", 9,
                    ["--notify", f"{NOTIFY_AT} {NOTIFICATION}",
                     "--tap", f"{TAP_AT} {TAP_POS[0]} {TAP_POS[1]}"])
    add_tap(notify, TAP_AT, TAP_POS)

    def out_to_black(frames):
        return frames[:-n] + fade(frames[-1], n, False)

    def in_from_black(frames):
        return fade(frames[0], n, True) + frames

    return (out_to_black(quarter)
            + title_segment(NAME_CARD) + title_segment(THEMES_CARD)
            + out_to_black(in_from_black(themes))
            + title_segment(NOTIFY_CARD)
            + in_from_black(notify))


def ffmpeg(*args):
    subprocess.run(["ffmpeg", "-y", "-loglevel", "error", *args], cwd=ROOT, check=True)


def encode(frames, gif, mp4, dither, lossy):
    out = WORK / "frames"
    shutil.rmtree(out, ignore_errors=True)
    out.mkdir(parents=True)
    for i, frame in enumerate(frames):
        frame.save(out / f"{i:05d}.png", compress_level=1)
    source = ["-framerate", str(FPS), "-i", str(out / "%05d.png")]

    ffmpeg(*source, "-c:v", "libx264", "-preset", "slow", "-crf", "18", "-pix_fmt", "yuv420p",
           "-movflags", "+faststart", str(mp4))

    raw = WORK / "raw.gif"
    ffmpeg(*source, "-vf",
           "split[a][b];[a]palettegen=stats_mode=full[p];"
           f"[b][p]paletteuse=dither={dither}:diff_mode=rectangle",
           "-loop", "0", str(raw))
    gif.parent.mkdir(parents=True, exist_ok=True)
    squeeze = [f"--lossy={lossy}"] if lossy else []
    subprocess.run(["gifsicle", "-O3", *squeeze, str(raw), "-o", str(gif)], check=True)


def make(make_frames, gif, mp4, description):
    """Command line of a video script: builds the recorder, records and encodes."""
    parser = argparse.ArgumentParser(description=description)
    parser.add_argument("--dither", default="none", help="ffmpeg paletteuse dither mode")
    parser.add_argument("--lossy", type=int, default=0, help="gifsicle lossy level, 0 = off")
    options = parser.parse_args()

    for tool in ("ffmpeg", "gifsicle"):
        if not shutil.which(tool):
            sys.exit(f"{tool} not found. Install it with: brew install {tool}")
    build()
    frames = make_frames()
    encode(frames, gif, mp4, options.dither, options.lossy)

    size = gif.stat().st_size
    print(f"{gif.relative_to(ROOT)}: {len(frames) / FPS:.1f} s, {size / 1e6:.1f} MB")
    print(f"{mp4.relative_to(ROOT)}: {mp4.stat().st_size / 1e6:.1f} MB")
    if size > MAX_GIF_BYTES:
        print("The GIF is over 10 MB: try --lossy 40.")


if __name__ == "__main__":
    make(storyboard, GIF, MP4, __doc__.splitlines()[0])
