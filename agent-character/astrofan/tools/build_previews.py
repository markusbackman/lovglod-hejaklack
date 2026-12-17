#!/usr/bin/env python3
"""One contact sheet per track in preview/, built from the rendered cells."""
from pathlib import Path

from PIL import Image

import agent_buddy  # noqa: F401  (puts Agent Buddy's tools on sys.path)
from render_astrofan import CELL_H, CELL_W
from validate_frames import DIRECTIONS, STEPS

CHARACTER = Path(__file__).resolve().parents[1]
COLUMNS = 6


def main():
    destination = CHARACTER / "preview"
    destination.mkdir(exist_ok=True)
    for track in DIRECTIONS:
        sheet = Image.new("RGB", (COLUMNS * CELL_W, (STEPS // COLUMNS) * CELL_H))
        for index in range(STEPS):
            row, column = divmod(index, COLUMNS)
            sheet.paste(Image.open(CHARACTER / f"sprites/{track}-{index:02d}.png"),
                        (column * CELL_W, row * CELL_H))
        sheet.save(destination / f"{track}.png")
    print(f"Wrote {len(DIRECTIONS)} contact sheets to {destination}")


if __name__ == "__main__":
    main()
