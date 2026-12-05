#!/usr/bin/env python3
"""Build the firmware and copy it into the web flasher repo.

Flash offsets and file paths come from PlatformIO's own build metadata, so the
web flasher writes the same images to the same places as `pio run -t upload`.
Nothing is committed or pushed.
"""

import argparse
import json
import shutil
import subprocess
import sys
from datetime import date
from pathlib import Path

ENV = "WT32-SC01-PLUS"
SLUG = "checkpoint-clock"
ROOT = Path(__file__).resolve().parent.parent
BUILD_DIR = ROOT / ".pio" / "build" / ENV
DEFAULT_FLASHER = Path.home() / "Documents/git_repos/ryanch.github.io/esp32_bin_loader"


def find_pio():
    bundled = Path.home() / ".platformio/penv/bin/pio"
    pio = shutil.which("pio") or (str(bundled) if bundled.exists() else None)
    if not pio:
        sys.exit("ERROR: PlatformIO (pio) not found")
    return pio


def build():
    pio = find_pio()
    run = [pio, "run", "-e", ENV]
    subprocess.run(run, cwd=ROOT, check=True)
    # Writes idedata.json; its stdout is the same JSON on one huge line.
    subprocess.run([*run, "-t", "idedata"], cwd=ROOT, check=True,
                   stdout=subprocess.DEVNULL)


def flash_images():
    """Return [(offset, source path)] for everything `pio run -t upload` writes."""
    data = json.loads((BUILD_DIR / "idedata.json").read_text())
    extra = data["extra"]
    images = [(int(i["offset"], 16), Path(i["path"])) for i in extra["flash_images"]]
    app = Path(data["prog_path"]).with_suffix(".bin")
    images.append((int(extra["application_offset"], 16), app))
    images.sort()

    end = 0
    for offset, path in images:
        if not path.is_file():
            sys.exit(f"ERROR: missing build output: {path}")
        if offset < end:
            sys.exit(f"ERROR: {path.name} at {offset:#x} overlaps the image before it")
        end = offset + path.stat().st_size
    return images


def publish(flasher, images):
    project = flasher / "projects" / SLUG
    manifest_path = project / "manifest.json"
    registry_path = flasher / "registry.json"

    manifest = json.loads(manifest_path.read_text())
    registry = json.loads(registry_path.read_text())
    entry = next((p for p in registry["projects"] if p["slug"] == SLUG), None)
    builds = manifest["builds"]
    if entry is None or len(builds) != 1:
        sys.exit(f"ERROR: expected one '{SLUG}' registry entry with one build")

    firmware_dir = project / "firmware"
    firmware_dir.mkdir(exist_ok=True)
    parts = []
    for offset, source in images:
        shutil.copyfile(source, firmware_dir / source.name)
        parts.append({"path": f"firmware/{source.name}", "offset": offset})
        print(f"  {offset:#08x}  {source.name}  ({source.stat().st_size:,} bytes)")

    builds[0]["parts"] = parts
    manifest_path.write_text(json.dumps(manifest, indent=2))

    entry["lastUpdated"] = date.today().isoformat()
    # Keys match the names scripts/add_project.py uses.
    entry["sourcePaths"] = {source.stem: str(source) for _, source in images}
    registry_path.write_text(json.dumps(registry, indent=2))


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--flasher-dir", type=Path, default=DEFAULT_FLASHER)
    flasher = parser.parse_args().flasher_dir.expanduser().resolve()

    if not (flasher / "projects" / SLUG / "manifest.json").is_file():
        sys.exit(f"ERROR: no '{SLUG}' project in {flasher}")

    dirty = subprocess.run(["git", "status", "--porcelain"], cwd=ROOT,
                           capture_output=True, text=True).stdout.strip()

    build()
    print(f"\nCopying to {flasher}")
    publish(flasher, flash_images())

    if dirty:
        print("\nWARNING: this build includes uncommitted changes in the firmware repo.")
    print("\nDone. Test the flasher locally, then commit and push the flasher repo.")


if __name__ == "__main__":
    main()
