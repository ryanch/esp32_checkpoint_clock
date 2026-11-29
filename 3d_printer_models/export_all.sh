#!/usr/bin/env bash
# Export every printable part of alarm_clock_case.scad to
# {part}_checkpoint_alarm_clock.3mf in this directory.
set -euo pipefail

dir="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
scad="$dir/alarm_clock_case.scad"

if command -v openscad >/dev/null 2>&1; then
    openscad=openscad
elif [ -x /Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD ]; then
    openscad=/Applications/OpenSCAD.app/Contents/MacOS/OpenSCAD
else
    echo "error: OpenSCAD not found (install it or add it to PATH)" >&2
    exit 1
fi

parts=(top base screw cover cover_screw feet)

for part in "${parts[@]}"; do
    out="$dir/${part}_checkpoint_alarm_clock.3mf"
    echo "==> $part -> $(basename "$out")"
    "$openscad" -o "$out" -D "part=\"$part\"" "$scad"
done

echo "Done."
