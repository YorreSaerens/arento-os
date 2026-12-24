#!/usr/bin/env python3
"""Checks a PPM screenshot of the Arento desktop: is the taskbar there?

The taskbar is a strip of 48 pixels along the bottom: nearly the whole width changes colour at its top
edge, and inside the strip hardly anything changes from top to bottom. A console, a sign-in screen or
a boot logo has no such edge. The first-run wizard covers the desktop and has no taskbar; it is
accepted by its large even area with text on it. Run this after the serial report, not instead of it.
"""
import sys
from collections import Counter


def read_ppm(path):
    with open(path, "rb") as f:
        if f.readline().strip() != b"P6":
            raise SystemExit("ERROR: not a P6 picture")
        line = f.readline()
        while line.startswith(b"#"):
            line = f.readline()
        width, height = map(int, line.split())
        f.readline()
        return width, height, f.read()


def main():
    width, height, data = read_ppm(sys.argv[1])

    def pixel(x, y):
        at = (y * width + x) * 3
        return data[at:at + 3]

    def look(y0, y1):
        colours = Counter(tuple(c // 6 for c in pixel(x, y)) for y in range(y0, y1, 3) for x in range(0, width, 5))
        total = sum(colours.values())
        return colours.most_common(1)[0][1] / total, len(colours)

    def changed(y0, y1, least):
        columns = range(0, width, 3)
        return sum(max(abs(a - b) for a, b in zip(pixel(x, y0), pixel(x, y1))) > least for x in columns) / len(columns)

    edge = changed(height - 51, height - 45, 6)
    inside = changed(height - 44, height - 4, 6)
    top_share, top_colours = look(0, height - 60)
    print(f"{width}x{height}: {edge:.0%} changes at the taskbar edge, {inside:.0%} inside the strip; "
          f"above it {top_share:.0%} one colour, {top_colours} colours")
    if top_colours < 40:
        raise SystemExit("ERROR: the screen is (almost) empty: no wallpaper, no window")
    taskbar = edge >= 0.6 and inside <= 0.4
    wizard = 0.35 <= top_share <= 0.97 and top_colours >= 100
    if not (taskbar or wizard):
        raise SystemExit("ERROR: no taskbar and no first-run wizard on the screen")
    print("Desktop found:", "taskbar" if taskbar else "first-run wizard")


if __name__ == "__main__":
    main()
