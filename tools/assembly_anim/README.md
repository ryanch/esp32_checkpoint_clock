# Assembly animation

Builds `docs/images/assembly.gif`, the overview animation of the case going
together in the order of the Instructables steps (4 to 11).

Needs OpenSCAD (with BOSL2), ffmpeg, Python with Pillow, and optionally gifsicle.
The caption font path in `animate.py` is the macOS Arial Bold.

```sh
python3 tools/assembly_anim/animate.py --stills     # one frame per step: temp/assembly_anim/contact.png
python3 tools/assembly_anim/animate.py              # the full GIF
python3 tools/assembly_anim/animate.py --segment 6 -o temp/assembly_anim/step.gif   # just one segment
```

- `animate.py`: timeline, camera moves, captions and encoding.
- `scene.scad`: mock-ups of the board, speaker, cables and screwdriver. These are
  approximations, including the port positions on the back of the board.
- `parts.scad`: exports a single foot.

The printed parts are exported from `3d_printer_models/alarm_clock_case.scad`
into `temp/assembly_anim/` and re-exported when that file changes. Their placement
in `animate.py` has to be updated by hand if the way they fit together changes.
