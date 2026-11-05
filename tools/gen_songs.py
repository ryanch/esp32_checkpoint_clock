#!/usr/bin/env python3
"""Generate the alarm songs: src/assets/songs.{c,h} and one src/assets/song_<id>.c each.

Each song is a MIDI file in tools/songs/ from the Mutopia Project (mutopiaproject.org),
typeset from public-domain scores. Most are public domain; the CC BY-SA ones keep their
licence and credit in their own generated file. All tracks and channels are merged into one
list of note events, time-ordered:

  {note, velocity, wait, len}   wait = time to the next event, len = note length,
                                both in TICK_MS units; len 255 = let it ring out
                                note 0 = rest (only to make a gap longer than 255 ticks)

Usage: python3 tools/gen_songs.py [--info]   (--info prints lengths without writing)
No dependencies beyond the standard library.
"""
import argparse
import os
import struct

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC_DIR = os.path.join(ROOT, "tools", "songs")
OUT_DIR = os.path.join(ROOT, "src", "assets")

TICK_MS = 5
MAX_TICKS = 255

PD = "Public Domain"
CC_BY_SA_25 = "Creative Commons Attribution-ShareAlike 2.5 (https://creativecommons.org/licenses/by-sa/2.5/)"
CC_BY_SA_30 = "Creative Commons Attribution-ShareAlike 3.0 (https://creativecommons.org/licenses/by-sa/3.0/)"

# The order is the order on the Settings card, and the saved setting is an index into it:
# only append. `speed` scales the MIDI file's tempo (some files carry a placeholder one).
SONGS = [
    dict(id="turkish_march", name="Turkish March", file="turkish_march.mid", speed=2.0,  # file says q=60; play q=120
         title="Mozart, Sonata K. 331, III. Rondo alla Turca", license=PD,
         source="https://www.mutopiaproject.org/ftp/MozartWA/KV331/KV331_3_RondoAllaTurca/"),
    dict(id="fur_elise", name="Fur Elise", file="fur_elise.mid", speed=1.35,  # 16th = 154 ms
         title="Beethoven, Fur Elise, WoO 59", license=PD,
         source="https://www.mutopiaproject.org/ftp/BeethovenLv/WoO59/fur_Elise_WoO59/"),
    dict(id="moonlight3", name="Moonlight 3rd Mvt", file="moonlight3.mid", speed=2.8,  # file says q=60; Presto agitato q=168
         title="Beethoven, Sonata No. 14 'Moonlight', Op. 27 No. 2, III. Presto agitato",
         license=CC_BY_SA_25,
         source="https://www.mutopiaproject.org/ftp/BeethovenLv/O27/moonlight/"),
    dict(id="entertainer", name="The Entertainer", file="entertainer.mid", speed=1.0,
         title="Joplin, The Entertainer", license=PD,
         source="https://www.mutopiaproject.org/ftp/JoplinS/entertainer/"),
    dict(id="sonata_k545_1", name="Sonata in C", file="sonata_k545_1.mid", speed=1.0,
         title="Mozart, Sonata No. 16 in C, K. 545, I. Allegro", license=CC_BY_SA_30,
         source="https://www.mutopiaproject.org/ftp/MozartWA/KV545/K545-1/"),
    dict(id="minute_waltz", name="Minute Waltz", file="minute_waltz.mid", speed=1.0,
         title="Chopin, Valse Op. 64 No. 1 'Minute Waltz'", license=PD,
         source="https://www.mutopiaproject.org/ftp/ChopinFF/O64/chopin_valse_op64_no1/"),
]


def vlq(d, i):
    v = 0
    while True:
        b = d[i]
        i += 1
        v = (v << 7) | (b & 0x7F)
        if b < 0x80:
            return v, i


def read_midi(path):
    """Returns (notes, tempos, division): notes as (start_tick, end_tick, pitch, velocity)."""
    d = open(path, "rb").read()
    if d[:4] != b"MThd":
        raise ValueError(f"{path}: not a MIDI file")
    _, ntracks, division = struct.unpack(">HHH", d[8:14])
    if division & 0x8000:
        raise ValueError(f"{path}: SMPTE time division not supported")
    i = 14
    notes, tempos = [], []
    for _ in range(ntracks):
        if d[i:i + 4] != b"MTrk":
            raise ValueError(f"{path}: bad track header")
        end = i + 8 + struct.unpack(">I", d[i + 4:i + 8])[0]
        j, t, status = i + 8, 0, 0
        on = {}  # (channel, pitch) -> [(start, velocity)]
        while j < end:
            dt, j = vlq(d, j)
            t += dt
            b = d[j]
            if b == 0xFF:
                typ = d[j + 1]
                length, k = vlq(d, j + 2)
                if typ == 0x51:
                    tempos.append((t, int.from_bytes(d[k:k + 3], "big")))
                j = k + length
                continue
            if b in (0xF0, 0xF7):
                length, k = vlq(d, j + 1)
                j = k + length
                continue
            if b & 0x80:
                status = b
                j += 1
            kind, ch = status & 0xF0, status & 0x0F
            if kind in (0xC0, 0xD0):
                j += 1
                continue
            a, v = d[j], d[j + 1]
            j += 2
            if kind == 0x90 and v > 0:
                on.setdefault((ch, a), []).append((t, v))
            elif kind == 0x80 or (kind == 0x90 and v == 0):
                if on.get((ch, a)):
                    start, vel = on[(ch, a)].pop(0)
                    notes.append((start, t, a, vel))
        for (ch, a), starts in on.items():  # never released: ring out
            notes.extend((s, None, a, v) for s, v in starts)
        i = end
    return notes, sorted(tempos), division


def tick_to_ms(tempos, division, speed):
    """Returns a function mapping a MIDI tick to milliseconds, following the tempo map."""
    points = []  # (tick, ms at tick, us per quarter from here)
    ms, last, us = 0.0, 0, 500000
    for tick, tempo in tempos:
        ms += (tick - last) * us / division / 1000
        last, us = tick, tempo
        points.append((tick, ms, us))
    points.insert(0, (0, 0.0, 500000))

    def conv(tick):
        base = points[0]
        for p in points:
            if p[0] > tick:
                break
            base = p
        return (base[1] + (tick - base[0]) * base[2] / division / 1000) / speed
    return conv


def encode(song):
    notes, tempos, division = read_midi(os.path.join(SRC_DIR, song["file"]))
    to_ms = tick_to_ms(tempos, division, song["speed"])
    timed = []
    for start, end, pitch, vel in notes:
        t0 = round(to_ms(start) / TICK_MS)  # absolute times are rounded, so no drift
        length = MAX_TICKS if end is None else max(1, round(to_ms(end) / TICK_MS) - t0)
        timed.append((t0, pitch, vel, min(length, MAX_TICKS)))
    timed.sort()
    first = timed[0][0]
    events = []  # [note, vel, wait, len]
    now = first
    for t, pitch, vel, length in timed:
        gap = t - now
        if events:
            while gap > MAX_TICKS:  # pad the previous event's wait with rests
                take = min(gap, MAX_TICKS)
                events[-1][2] = take
                gap -= take
                events.append([0, 0, 0, 0])
            events[-1][2] = gap
        now = t
        events.append([pitch, vel, 0, length])
    events[-1][2] = min(MAX_TICKS, events[-1][3])  # let the last chord ring before the end
    total_ms = (now - first + events[-1][2]) * TICK_MS
    return events, total_ms


def c_name(song):
    return f"song_{song['id']}"


def write_song(song, events):
    lic = song["license"]
    lines = [
        f"// GENERATED by tools/gen_songs.py from tools/songs/{song['file']} -- do not edit.",
        f"// {song['title']}.",
        f"// Typeset by the Mutopia Project, {song['source']}",
        f"// Licence: {lic}.",
    ]
    if lic != PD:
        lines.append("// This file (the note data derived from that edition) is shared under the same licence.")
    lines += ['#include "songs.h"', "", f"const song_note {c_name(song)}[{len(events)}] = {{"]
    row = []
    for e in events:
        row.append("{%d,%d,%d,%d}" % tuple(e))
        if len(row) == 10:
            lines.append("  " + ", ".join(row) + ",")
            row = []
    if row:
        lines.append("  " + ", ".join(row) + ",")
    lines.append("};")
    with open(os.path.join(OUT_DIR, f"{c_name(song)}.c"), "w") as f:
        f.write("\n".join(lines) + "\n")


def write_table(results):
    h = [
        "// GENERATED by tools/gen_songs.py -- do not edit.",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "#ifdef __cplusplus",
        'extern "C" {',
        "#endif",
        "",
        f"#define SONG_TICK_MS {TICK_MS}",
        "",
        "// A note event: start `note` (MIDI number; 0 = rest) at `vel` (1-127), hold it for",
        "// `len` ticks (255 = let it ring out), then wait `wait` ticks before the next event.",
        "typedef struct {",
        "  uint8_t note, vel, wait, len;",
        "} song_note;",
        "",
        "typedef struct {",
        "  const char *name;  // shown on the Settings card",
        "  const song_note *notes;",
        "  uint32_t count;",
        "  uint32_t length_ms;",
        "} song_info;",
        "",
        "// In Settings order; the saved setting is an index into this table.",
        "extern const song_info songs[];",
        f"#define SONG_COUNT {len(results)}",
        "",
    ]
    h += [f"extern const song_note {c_name(s)}[{len(ev)}];" for s, ev, _ in results]
    h += ["", "#ifdef __cplusplus", "}", "#endif", ""]
    c = ["// GENERATED by tools/gen_songs.py -- do not edit.", '#include "songs.h"', "",
         "const song_info songs[SONG_COUNT] = {"]
    c += [f'  {{"{s["name"]}", {c_name(s)}, {len(ev)}, {ms}}},' for s, ev, ms in results]
    c += ["};", ""]
    with open(os.path.join(OUT_DIR, "songs.h"), "w") as f:
        f.write("\n".join(h))
    with open(os.path.join(OUT_DIR, "songs.c"), "w") as f:
        f.write("\n".join(c))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--info", action="store_true", help="print song lengths, write nothing")
    args = ap.parse_args()
    results = []
    for song in SONGS:
        events, ms = encode(song)
        results.append((song, events, ms))
        print(f"{song['name']:20s} {len(events):5d} events  {len(events) * 4 / 1024:5.1f} KB  "
              f"{ms / 60000:4.1f} min")
    if args.info:
        return
    for song, events, _ in results:
        write_song(song, events)
    write_table(results)


if __name__ == "__main__":
    main()
