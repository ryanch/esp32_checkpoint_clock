#!/usr/bin/env bash
# Build the UI for the desktop (SDL2) and run it locally.
set -euo pipefail
cd "$(dirname "$0")"

PIO="$(command -v pio || true)"
[ -z "$PIO" ] && [ -x "$HOME/.platformio/penv/bin/pio" ] && PIO="$HOME/.platformio/penv/bin/pio"
if [ -z "$PIO" ]; then
  echo "PlatformIO not found. Install it (https://platformio.org/install/cli) or the VS Code extension." >&2
  exit 1
fi

if ! command -v sdl2-config >/dev/null; then
  echo "SDL2 not found. Install it with: brew install sdl2" >&2
  exit 1
fi

"$PIO" run -e native_sdl
exec .pio/build/native_sdl/program
