#!/usr/bin/env python3
"""Write the app's 10x10 1-bit menu icon from the ASCII art below.

'#' = lit (black) pixel. Edit the art and re-run:
    python3 tools/make_icon.py
Needs Pillow (system python3 has it here).
"""

from pathlib import Path

from PIL import Image

# Double rainbow: outer and inner arc, each ending in a cloud.
ICON = """
...####...
.##....##.
#...##...#
#..#..#..#
#.#....#.#
#.#....#.#
#.#....#.#
.##....##.
####..####
####..####
"""

OUT = Path(__file__).resolve().parent.parent / "double_rainbow_10px.png"


def main() -> None:
    rows = ICON.strip("\n").split("\n")
    assert len(rows) == 10 and all(len(r) == 10 for r in rows), "icon must be 10x10"
    img = Image.new("1", (10, 10), 1)  # white background
    for y, row in enumerate(rows):
        for x, ch in enumerate(row):
            if ch == "#":
                img.putpixel((x, y), 0)
    img.save(OUT)
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()
