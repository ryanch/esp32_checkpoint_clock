#!/usr/bin/env python3
"""Render the Checkpoint Clock assembly animation (docs/images/assembly.gif)."""
import argparse, json, math, os, re, shutil, subprocess, sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
from PIL import Image, ImageDraw, ImageFont, ImageSequence

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
MODEL = ROOT / "3d_printer_models/alarm_clock_case.scad"
WORK = ROOT / "temp/assembly_anim"
STL = WORK / "stl"
OUT = ROOT / "docs/images/assembly.gif"
OPENSCAD = shutil.which("openscad") or "/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD"
FONT = "/System/Library/Fonts/Supplemental/Arial Bold.ttf"

NAMES = ("top_depth cable_x cable_z cable_exit_x cable_exit_z case_depth tilt mount_z seat_gap "
         "base_wall screw_head_h spk_front spk_w spk_l spk_h spk_wire_x spk_wire_y tab_x cover_cy "
         "foot_pos foot_disc_h wall in_h screen_w screen_h sx_l sx_r sz slot_depth").split()


def run(*args):
    r = subprocess.run([str(a) for a in args], capture_output=True, text=True)
    if r.returncode:
        sys.exit(r.stderr[-3000:])


def prepare():
    """Export the part meshes, read dimensions from the model, build the screen art."""
    STL.mkdir(parents=True, exist_ok=True)
    for name in ("top", "base", "screw", "cover", "cover_screw", "foot"):
        out = STL / f"{name}.stl"
        src = HERE / "parts.scad" if name == "foot" else MODEL
        if not out.exists() or out.stat().st_mtime < MODEL.stat().st_mtime:
            run(OPENSCAD, "--backend=manifold", "-o", out, "-D", f'part="{name}"', src)
    probe = WORK / "probe.scad"
    probe.write_text(f"include <{MODEL}>\necho(V=[{','.join(NAMES)}]);\n")
    run(OPENSCAD, "-o", WORK / "probe.echo", probe)
    values = re.search(r"V = (.*)", (WORK / "probe.echo").read_text()).group(1)
    screen_art()
    return dict(zip(NAMES, json.loads(values)))


def screen_art():
    """OpenSCAD cannot texture, so redraw one demo.gif frame as flat rectangles."""
    im = Image.open(ROOT / "docs/images/demo.gif").convert("L").resize((160, 107), Image.LANCZOS)
    w, h = 73.4, 49.0
    px, pz = w / 160, h / 107
    lines = ["module screen_art() {"]
    for lo, hi, col in ((14, 90, "#2a2a2c"), (90, 170, "#8d8b87"), (170, 256, "#f2efe9")):
        lines.append(f'  color("{col}") {{')
        for y in range(107):
            x = 0
            while x < 160:
                if lo <= im.getpixel((x, y)) < hi:
                    s = x
                    while x < 160 and lo <= im.getpixel((x, y)) < hi:
                        x += 1
                    lines.append(f"    translate([{s*px-w/2:.2f},0,{h/2-(y+1)*pz:.2f}]) "
                                 f"cube([{(x-s)*px:.2f},0.1,{pz+0.02:.2f}]);")
                else:
                    x += 1
        lines.append("  }")
    (WORK / "screen_art.scad").write_text("\n".join(lines + ["}"]))


# ---------- small matrix / path helpers ----------
def mul(*ms):
    r = ms[0]
    for m in ms[1:]:
        r = [[sum(r[i][k] * m[k][j] for k in range(4)) for j in range(4)] for i in range(4)]
    return r


def T(x=0, y=0, z=0):
    return [[1, 0, 0, x], [0, 1, 0, y], [0, 0, 1, z], [0, 0, 0, 1]]


def R(axis, deg):
    c, s = math.cos(math.radians(deg)), math.sin(math.radians(deg))
    i, j = {"x": (1, 2), "y": (2, 0), "z": (0, 1)}[axis]
    m = T()
    m[i][i], m[i][j], m[j][i], m[j][j] = c, -s, s, c
    return m


MIRROR_Z = [[1, 0, 0, 0], [0, 1, 0, 0], [0, 0, -1, 0], [0, 0, 0, 1]]


def at(m, p):
    return [sum(m[i][k] * v for k, v in enumerate((*p, 1))) for i in range(3)]


def ease(u, a=0.0, b=1.0):
    """Smooth 0..1 progress of u through the window a..b."""
    t = min(1, max(0, (u - a) / (b - a)))
    return t * t * (3 - 2 * t)


def mix(a, b, t):
    if isinstance(a, (int, float)):
        return a + (b - a) * t
    return [mix(x, y, t) for x, y in zip(a, b)]


def trim(pts, frac):
    """The first `frac` of a polyline."""
    seg = [math.dist(a, b) for a, b in zip(pts, pts[1:])]
    left = max(0.001, frac) * sum(seg)
    out = [pts[0]]
    for a, b, n in zip(pts, pts[1:], seg):
        if left <= n:
            out.append(mix(a, b, left / n if n else 0))
            break
        out.append(b)
        left -= n
    return out


def matrix(m):
    return "multmatrix([" + ",".join("[" + ",".join(f"{v:.5f}" for v in r) + "]" for r in m) + "])"


# ---------- scene ----------
class Scene:
    def __init__(self, k):
        self.k = k
        self.solid, self.clear = [], []
        self.G = T()                       # whole-clock transform (used to turn it over)
        self.L = mul(T(0, 0, k["case_depth"] * math.sin(math.radians(k["tilt"]))), R("x", -k["tilt"]))

    def add(self, body, m=None, color=None, alpha=1.0):
        c = f'color("{color}", {alpha}) ' if color else ""
        line = f"{matrix(mul(self.G, m or T()))} {c}{body};"
        (self.clear if alpha < 1 else self.solid).append(line)

    def base(self, ghost=False):
        self.add('part("base")', color="#4a78a8", alpha=0.3 if ghost else 1)

    def top(self, off=(0, 0, 0), ghost=False):
        d = self.k["top_depth"]
        self.add('part("top")', mul(self.L, T(*off), R("x", 90), T(0, 0, -d)), "#dcdad2", 0.4 if ghost else 1)

    def board(self, off=(0, 0, 0), lit=False):
        k = self.k
        holes = [[x, z] for x in (k["sx_l"], k["sx_r"]) for z in k["sz"]]
        self.add(f'board({k["screen_w"]},{k["screen_h"]},{k["wall"]+k["in_h"]/2},{holes},{str(lit).lower()})',
                 mul(self.L, T(*off)))

    def speaker(self, drop=0):
        """drop: distance below its seated position (above it once turned over)."""
        k = self.k
        self.add(f'speaker({k["spk_w"]},{k["spk_l"]},15)', T(0, self.spk_y(), -drop))

    def spk_y(self):
        return self.k["spk_front"] + self.k["spk_l"] / 2 + 0.4

    def wire(self, pts, d, col, plug, frac=1.0):
        """Draw a cable along world points, with its connector on the leading end."""
        pts = trim(pts, frac)
        self.add(f"cable({[[round(v, 2) for v in p] for p in pts]},{d})", color=col)
        if plug:
            a, b = pts[-2], pts[-1]
            if math.dist(a, b) < 0.5 and len(pts) > 2:
                a = pts[-3]
            v = [q - p for p, q in zip(a, b)]
            yaw = math.degrees(math.atan2(v[1], v[0]))
            pitch = -math.degrees(math.atan2(v[2], math.hypot(v[0], v[1])))
            self.add(f"{plug}()", mul(T(*b), R("z", yaw), R("y", pitch)))

    # cable routes (world coordinates)
    def usb_base(self):
        """Behind the clock -> back hole -> base's cable hole -> slot."""
        k, L = self.k, self.L
        ex, ez, y = k["cable_exit_x"], k["cable_exit_z"], k["top_depth"] + k["seat_gap"]
        return [[ex - 25, 125, 5], at(L, (ex, k["case_depth"] + 22, ez)), at(L, (ex, k["case_depth"], ez)),
                at(L, (-k["cable_x"], y + k["slot_depth"], k["cable_z"])),
                at(L, (-k["cable_x"], y + 3, k["cable_z"]))]

    def spk_base(self, drop=0):
        """Speaker terminal -> wire hole -> cable slot."""
        k = self.k
        return [[25, self.spk_y() + 4, 15 - drop], [k["spk_wire_x"], k["spk_wire_y"], min(8, 22 - drop)],
                [k["spk_wire_x"], k["spk_wire_y"], k["spk_h"]], [k["spk_wire_x"], k["spk_wire_y"], 43]]

    def free_ends(self):
        """Where the connectors rest after being fed through the base."""
        k, L = self.k, self.L
        return (at(L, (-k["cable_x"] + 6, -16, k["cable_z"] + 14)), at(L, (10, -12, k["cable_z"] + 20)))

    def through_top(self, off, dz):
        k = self.k
        x, z = k["cable_x"], k["cable_z"] + dz
        return [at(self.L, (x, y + off[1], z + off[2])) for y in (k["top_depth"] + 8, k["top_depth"] - 4)]

    def wires_to_board(self, top_off, board_off, usb_in=1.0, spk_in=1.0):
        k, L = self.k, self.L

        def p(x, y, z):
            return at(L, (x + board_off[0], y + board_off[1], z + board_off[2]))
        zc = k["wall"] + k["in_h"] / 2
        hold = (1 - usb_in) * 14
        usb_end = [p(k["screen_w"] / 2 + 6 + hold, 14 + hold, zc - 8), p(k["screen_w"] / 2 + 9 + hold, 7, zc - 8),
                   p(k["screen_w"] / 2 + 1 + hold, 7, zc - 8)]
        usb = self.usb_base() + self.through_top(top_off, -2) + usb_end
        hold = (1 - spk_in) * 14
        spk = self.spk_base() + self.through_top(top_off, 3) + [p(26, 17 + hold, zc - 3), p(26, 9.5 + hold, zc - 11)]
        self.wire(usb, 3.6, "#222226", "usb_plug")
        self.wire(spk, 1.7, "#d23b32", "spk_plug")

    def cover(self, drop=0):
        self.add('part("cover")', mul(T(0, 0, -drop), MIRROR_Z), "#5a9e6f")

    def cover_screw(self, sx, drop=0, spin=0):
        k = self.k
        self.add('part("cover_screw")', mul(T(sx * k["tab_x"], k["cover_cy"], -1 - drop), R("z", spin)),
                 "#f08a24")

    def foot(self, p, drop=0):
        self.add('part("foot")', T(p[0], p[1], -self.k["foot_disc_h"] - drop), "#c8403a")

    def screw(self, back=0, spin=0, driver=False):
        k = self.k
        y = k["top_depth"] + k["seat_gap"] + k["base_wall"] + k["screw_head_h"] + back
        self.add('part("screw")', mul(self.L, T(0, y, k["mount_z"]), R("y", spin), R("x", 90)), "#f08a24")
        if driver:
            self.add("screwdriver()", mul(self.L, T(0, y - 1.8, k["mount_z"]), R("y", spin)))

    def assembled(self, lit=True):
        self.base()
        self.top()
        self.board(lit=lit)
        self.screw()
        self.speaker()
        self.cover()
        for sx in (-1, 1):
            self.cover_screw(sx)
        for p in self.k["foot_pos"]:
            self.foot(p)
        self.wire(self.usb_base()[:3], 3.6, "#222226", None)

    def flip(self, t):
        """Turn the clock over (t: 0 upright .. 1 bottom up), lifting it on the way."""
        c = (0, 34, 30)
        self.G = mul(T(0, 0, 25 * math.sin(math.pi * t)), T(*c), R("y", 180 * t), T(*[-v for v in c]))


# ---------- timeline ----------
# camera: [target x, y, z, rot x, rot z, distance]
HERO = [0, 30, 30, 76, 28, 470]
UNDER = [0, 30, 45, 55, 25, 540]
REAR = [-8, 40, 40, 66, 215, 530]
MOUNT = [5, 15, 50, 68, 55, 560]
BOARD = [15, -15, 55, 70, 72, 560]
SNAP = [5, -5, 48, 72, 35, 540]
SEAT = [0, 40, 38, 68, 125, 560]
BOTTOM = [0, 30, 42, 52, 20, 520]
FEET = [0, 30, 38, 48, 28, 480]
TOP_AWAY = (0, -55, 22)
BOARD_AWAY = (0, -102, 22)


def opener(s, u):
    e = ease(u, 0.35, 0.8)
    if e == 0:
        s.assembled()
    else:
        s.base()
        s.top((0, -45 * e, 14 * e))
        s.board((0, -100 * e, 24 * e), lit=True)
        s.screw(back=75 * e)
        s.speaker(drop=32 * e)
        s.cover(drop=55 * e)
        for sx in (-1, 1):
            s.cover_screw(sx, drop=80 * e)
        for p in s.k["foot_pos"]:
            s.foot(p, drop=68 * e)
    return mix(HERO, [0, 5, 18, 79, 62, 760], e)


def step4(s, u):
    s.flip(ease(u, 0.0, 0.2))
    drop = 55 * (1 - ease(u, 0.62, 0.9))
    s.base(ghost=True)
    if u > 0.19:                                          # appears once the base is bottom up
        s.speaker(drop)
        free = s.free_ends()[1]
        s.wire(s.spk_base(drop) + [free], 1.7, "#d23b32", "spk_plug", ease(u, 0.22, 0.6))
    return mix(HERO, UNDER, ease(u, 0, 0.25))


def step5(s, u):
    s.flip(1 - ease(u, 0.0, 0.22))
    s.base(ghost=True)
    s.speaker()
    s.wire(s.spk_base() + [s.free_ends()[1]], 1.7, "#d23b32", "spk_plug")
    if u > 0.28:
        s.wire(s.usb_base() + [s.free_ends()[0]], 3.6, "#222226", "usb_plug", mix(0.12, 1, ease(u, 0.32, 0.92)))
    return mix(UNDER, REAR, ease(u, 0, 0.3))


def step6(s, u):
    come = ease(u, 0.0, 0.3)
    off = mix([0, -120, 70], list(TOP_AWAY), come)
    s.base()
    s.speaker()
    usb_free, spk_free = s.free_ends()
    for base, free, dz, d, col, plug, a, b in (
            (s.usb_base(), usb_free, -2, 3.6, "#222226", "usb_plug", 0.35, 0.65),
            (s.spk_base(), spk_free, 3, 1.7, "#d23b32", "spk_plug", 0.65, 0.95)):
        t = ease(u, a, b)
        if t == 0:
            s.wire(base + [free], d, col, plug)
        else:
            hole = s.through_top(off, dz)
            end = at(s.L, (s.k["cable_x"] + 3, off[1] - 18, s.k["cable_z"] + off[2] + dz * 3))
            path = base + hole + [end]
            start = sum(map(math.dist, base, base[1:])) / sum(map(math.dist, path, path[1:]))
            s.wire(path, d, col, plug, mix(start, 1, t))
    s.top(tuple(off), ghost=False)
    return mix(REAR, MOUNT, ease(u, 0, 0.3))


def step7(s, u):
    come = ease(u, 0.0, 0.3)
    board = mix([0, -190, 60], list(BOARD_AWAY), come)
    s.base()
    s.speaker()
    s.top(TOP_AWAY)
    s.wires_to_board(TOP_AWAY, board, usb_in=ease(u, 0.62, 0.85), spk_in=ease(u, 0.32, 0.55))
    s.board(board)
    return mix(MOUNT, BOARD, ease(u, 0, 0.3))


def step8(s, u):
    go = ease(u, 0.2, 0.68)
    y = mix(BOARD_AWAY[1], TOP_AWAY[1] - 5, go)          # stops just proud of the pocket ...
    y += 5 * ease(u, 0.76, 0.82)                          # ... then clicks home
    board = [0, y, TOP_AWAY[2]]
    s.base()
    s.speaker()
    s.top(TOP_AWAY, ghost=u > 0.55)
    s.wires_to_board(TOP_AWAY, board)
    s.board(board)
    return mix(BOARD, SNAP, ease(u, 0, 0.4))


def step9(s, u):
    off = mix(list(TOP_AWAY), [0, 0, 0], ease(u, 0.04, 0.28))
    s.base(ghost=u > 0.3)
    s.speaker()
    s.top(tuple(off))
    s.board(tuple(off))
    s.wires_to_board(off, off)
    approach = ease(u, 0.34, 0.52)
    back_off = ease(u, 0.52, 0.62)                        # counter-clockwise to find the thread
    drive = ease(u, 0.64, 0.94)                           # clockwise to tighten
    back = mix(80, 9, approach) - 9 * drive
    spin = 200 * back_off - 920 * drive                   # -Y spin is clockwise seen from the head
    if u > 0.3:
        s.screw(back, spin, driver=u > 0.36)
    return mix(mix(SNAP, SEAT, ease(u, 0, 0.35)), [0, 40, 36, 70, 140, 520], ease(u, 0.5, 1))


def closed(s):
    s.base()
    s.top()
    s.board()
    s.screw()
    s.wire(s.usb_base()[:3], 3.6, "#222226", None)


def step10(s, u):
    s.flip(ease(u, 0.0, 0.16))
    closed(s)
    lift = 45 * (ease(u, 0.16, 0.24) - ease(u, 0.36, 0.45))
    s.speaker(lift)
    if u > 0.23:                                          # adhesive strip onto the back of the speaker
        if u < 0.36:
            s.add("adhesive()", T(mix(75, 0, ease(u, 0.24, 0.33)), s.spk_y(), 15.2 - lift))
    if u > 0.46:
        s.cover(55 * (1 - ease(u, 0.46, 0.6)))
    for sx, a in ((-1, 0.6), (1, 0.78)):
        if u > a:
            come, ccw, cw = ease(u, a, a + 0.07), ease(u, a + 0.07, a + 0.1), ease(u, a + 0.11, a + 0.19)
            s.cover_screw(sx, drop=mix(45, 8, come) - 8 * cw, spin=-150 * ccw + 800 * cw)
    return mix([0, 40, 36, 70, 140, 520], mix(HERO, BOTTOM, 1), ease(u, 0, 0.2))


def step11(s, u):
    s.flip(1)
    closed(s)
    s.speaker()
    s.cover()
    for sx in (-1, 1):
        s.cover_screw(sx)
    for i, p in enumerate(s.k["foot_pos"]):
        a = 0.08 + i * 0.2
        if a < u < a + 0.2:
            s.add("glue_dot()", T(p[0], p[1], -0.3))
        if u > a + 0.06:
            s.foot(p, drop=40 * (1 - ease(u, a + 0.06, a + 0.2)))
    return mix(BOTTOM, FEET, ease(u, 0, 0.3))


def finale(s, u):
    s.flip(1 - ease(u, 0.0, 0.35))
    s.assembled(lit=u > 0.45)
    return mix(FEET, HERO, ease(u, 0.0, 0.6))


SEGMENTS = [  # function, seconds, caption, representative moment for --stills
    (opener, 3.2, "Checkpoint Clock", 0.0),
    (step4, 3.2, "Step 4: Install the speaker", 0.7),
    (step5, 2.6, "Step 5: Feed the USB-C cable through the base", 0.8),
    (step6, 2.8, "Step 6: Feed the wires through the top mount", 0.85),
    (step7, 2.6, "Step 7: Connect the wires to the board", 0.7),
    (step8, 2.4, "Step 8: Snap the screen into the top mount", 0.62),
    (step9, 3.8, "Step 9: Secure the top to the base", 0.74),
    (step10, 4.4, "Step 10: Secure the speaker and attach the cover", 0.72),
    (step11, 2.4, "Step 11: Glue on the feet", 0.58),
    (finale, 2.8, "Checkpoint Clock", 0.99),
]


def render(job):
    k, index, u, path, size = job
    func, _, caption, _ = SEGMENTS[index]
    s = Scene(k)
    cam = func(s, u)
    src = path.with_suffix(".scad")
    src.write_text("\n".join([f'stl_dir="{STL}";', f"include <{HERE / 'scene.scad'}>",
                              f"include <{WORK / 'screen_art.scad'}>"] + s.solid + s.clear))
    x, y, z, rx, rz, dist = cam
    big = path.with_suffix(".big.png")
    run(OPENSCAD, "--backend=manifold", "-o", big, f"--imgsize={size[0]*2},{size[1]*2}",
        f"--camera={x},{y},{z},{rx},0,{rz},{dist}", "--projection=p", "--colorscheme=Tomorrow",
        "--csglimit=2000000", src)
    im = Image.open(big).convert("RGB").resize(size, Image.LANCZOS)
    d = ImageDraw.Draw(im)
    scale = size[0] / 800
    font = ImageFont.truetype(FONT, int((40 if caption == "Checkpoint Clock" else 29) * scale))
    bar = int(66 * scale)
    d.rectangle([0, size[1] - bar, size[0], size[1]], fill="#1f2430")
    d.text((size[0] / 2, size[1] - bar / 2), caption, font=font, fill="white", anchor="mm")
    im.save(path)
    big.unlink()


def main():
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--stills", action="store_true", help="one frame per segment, plus a contact sheet")
    ap.add_argument("--segment", type=int, help="render only this segment index (0-based) as a GIF")
    ap.add_argument("--fps", type=int, default=12)
    ap.add_argument("--width", type=int, default=800)
    ap.add_argument("--jobs", type=int, default=max(1, (os.cpu_count() or 4) // 2))
    ap.add_argument("-o", "--out", type=Path, default=OUT)
    a = ap.parse_args()
    size = (a.width, a.width * 3 // 4)
    k = prepare()
    frames = WORK / ("stills" if a.stills else "frames")
    shutil.rmtree(frames, ignore_errors=True)
    frames.mkdir(parents=True)
    jobs = []
    for i, (_, secs, _, still) in enumerate(SEGMENTS):
        if a.segment not in (None, i):
            continue
        n = 1 if a.stills else round(secs * a.fps)
        for f in range(n):
            u = still if a.stills else f / n
            jobs.append((k, i, u, frames / f"{len(jobs):05d}.png", size))
    print(f"rendering {len(jobs)} frames")
    with ThreadPoolExecutor(a.jobs) as pool:
        for n, _ in enumerate(pool.map(render, jobs), 1):
            if n % 25 == 0:
                print(f"  {n}/{len(jobs)}", flush=True)
    if a.stills:
        sheet = Image.new("RGB", (size[0] * 2, size[1] * ((len(jobs) + 1) // 2)), "white")
        for n, job in enumerate(jobs):
            sheet.paste(Image.open(job[3]), ((n % 2) * size[0], (n // 2) * size[1]))
        sheet.resize((size[0], sheet.height // 2), Image.LANCZOS).save(WORK / "contact.png")
        print(WORK / "contact.png")
        return
    a.out.parent.mkdir(parents=True, exist_ok=True)
    run("ffmpeg", "-y", "-loglevel", "error", "-framerate", a.fps, "-i", frames / "%05d.png", "-vf",
        "split[a][b];[a]palettegen=stats_mode=full[p];[b][p]paletteuse=dither=bayer:bayer_scale=4:diff_mode=rectangle",
        "-loop", "0", a.out)
    if shutil.which("gifsicle"):
        run("gifsicle", "-O3", "--lossy=30", "-b", a.out)
    print(f"{a.out}  {a.out.stat().st_size/1e6:.2f} MB")


if __name__ == "__main__":
    main()
