#!/usr/bin/env python3
"""Records the "setting up WiFi" animation and encodes it.

Same recorder and requirements as make_demo.py. Writes docs/images/wifi_setup.gif plus
temp/demo/wifi_setup.mp4.

    temp/demo-venv/bin/python tools/demo/make_wifi_video.py
"""
import re

from make_demo import FPS, ROOT, WORK, add_tap, fade, make, record, title_segment

GIF = ROOT / "docs" / "images" / "wifi_setup.gif"
MP4 = WORK / "wifi_setup.mp4"

TITLE_CARD = (["Setting Up WiFi"], None)

SSID = "HomeWiFi"  # made-up sample network; letters and digits only
PASSWORD = "clock123"

START = "10:52:00"
THEME = "checkpoint"
KEY_SECONDS = 0.4  # between key presses
END_HOLD = 2.5     # on the clock after the last tap

# Where to tap, in screen pixels.
CLOCK_LEFT = (120, 160)    # left half of the clock: timer selection
GEAR = (42, 278)
ARROW_DOWN = (240, 290)    # settings: previous card
CONFIGURE = (240, 221)
PASSWORD_FIELD = (200, 78)
SAVE = (175, 124)
SETTINGS_X = (440, 40)
TIMERS_X = (440, 40)


class Script:
    """The taps and key presses, each placed a pause after the one before."""

    def __init__(self):
        self.time = 0.0
        self.args = []

    def tap(self, after, pos):
        self.time += after
        self.args += ["--tap", f"{self.time:.2f} {pos[0]} {pos[1]}"]

    def key(self, after, label):
        self.time += after
        self.args += ["--key", f"{self.time:.2f} {label}"]

    def type(self, text):
        """Presses the keys for `text`, switching the keyboard's mode as needed."""
        mode = "abc"
        for char in text:
            wanted = "1#" if char.isdigit() else "ABC" if char.isupper() else "abc"
            if wanted != mode:
                self.key(KEY_SECONDS, wanted)  # the mode buttons are labelled with it
                mode = wanted
            self.key(KEY_SECONDS, char)
        if mode != "abc":
            self.key(KEY_SECONDS, "abc")  # leave it as it was, for the next field


def script():
    s = Script()
    s.tap(2.0, CLOCK_LEFT)
    s.tap(1.8, GEAR)
    s.tap(1.8, ARROW_DOWN)       # Notifications
    s.tap(1.3, ARROW_DOWN)       # WiFi Settings
    s.tap(2.0, CONFIGURE)
    s.time += 1.0
    s.type(SSID)
    s.tap(0.9, PASSWORD_FIELD)
    s.time += 0.4
    s.type(PASSWORD)
    s.tap(1.2, SAVE)
    s.tap(1.4, ARROW_DOWN)       # settings reopens on its first card
    s.tap(1.0, ARROW_DOWN)
    s.tap(4.0, SETTINGS_X)       # after watching it connect
    s.tap(1.5, TIMERS_X)
    return s


def storyboard():
    s = script()
    frames = record("wifi", THEME, START, round(s.time + END_HOLD, 2), s.args)
    log = (WORK / "segments" / "wifi.log").read_text()
    for at, x, y, kind in re.findall(r"demo: tap ([\d.]+) (\d+) (\d+) (\w+)", log):
        add_tap(frames, float(at), (int(x), int(y)), quick=kind == "key")
    n = round(0.35 * FPS)
    return title_segment(TITLE_CARD) + fade(frames[0], n, True) + frames


if __name__ == "__main__":
    make(storyboard, GIF, MP4, __doc__.splitlines()[0])
