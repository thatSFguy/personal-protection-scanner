#!/usr/bin/env python3
"""Draw the app icon and write every size Tauri's bundler needs into src-tauri/icons."""
import os
from PIL import Image, ImageDraw

OUT = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), "src-tauri", "icons")
S = 1024


def draw():
    im = Image.new("RGBA", (S, S), (0, 0, 0, 0))
    d = ImageDraw.Draw(im)
    d.rounded_rectangle((40, 40, S - 40, S - 40), radius=210, fill=(25, 25, 25, 255))
    cx, cy = S // 2, int(S * 0.64)
    # Radio waves rising from the scanner
    for i, r in enumerate((150, 270, 390)):
        w = 46
        d.arc((cx - r, cy - r, cx + r, cy + r), start=215, end=325, fill=(51, 140, 237, 255), width=w)
    # A device that keeps showing up: orange dot with a surface ring
    d.ellipse((cx - 70, cy - 70, cx + 70, cy + 70), fill=(25, 25, 25, 255))
    d.ellipse((cx - 56, cy - 56, cx + 56, cy + 56), fill=(231, 102, 36, 255))
    return im


def main():
    os.makedirs(OUT, exist_ok=True)
    im = draw()
    im.save(os.path.join(OUT, "icon.png"))
    for name, size in [("32x32.png", 32), ("128x128.png", 128), ("128x128@2x.png", 256)]:
        im.resize((size, size), Image.LANCZOS).save(os.path.join(OUT, name))
    im.save(os.path.join(OUT, "icon.ico"), sizes=[(16, 16), (24, 24), (32, 32), (48, 48), (64, 64), (128, 128), (256, 256)])
    im.save(os.path.join(OUT, "icon.icns"))
    print("icons in", OUT)


if __name__ == "__main__":
    main()
