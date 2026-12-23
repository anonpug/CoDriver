#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
"""Draw release/icon.png: the orange tile of GarageBook's and MEthanol's icons
with a loudspeaker, from plain shapes. 256 x 256 RGBA."""
from pathlib import Path

from PIL import Image, ImageDraw

SIZE, SCALE = 256, 4
TOP, BOTTOM = (0xFF, 0x7A, 0x26), (0xC2, 0x3A, 0x00)


def draw():
    n = SIZE * SCALE
    ramp = Image.linear_gradient("L").resize((n, n))
    slope = Image.blend(ramp, ramp.transpose(Image.Transpose.ROTATE_90).transpose(Image.Transpose.FLIP_LEFT_RIGHT), 0.5)
    tile = Image.composite(Image.new("RGB", (n, n), BOTTOM), Image.new("RGB", (n, n), TOP), slope)
    mask = Image.new("L", (n, n), 0)
    ImageDraw.Draw(mask).rounded_rectangle((0, 0, n - 1, n - 1), radius=int(n * 0.2), fill=255)
    icon = Image.new("RGBA", (n, n), (0, 0, 0, 0))
    icon.paste(tile, (0, 0), mask)
    d = ImageDraw.Draw(icon)
    white, mid = (255, 255, 255, 255), n * 0.5
    d.rounded_rectangle((n * 0.17, n * 0.39, n * 0.33, n * 0.61), radius=n * 0.025, fill=white)
    d.polygon([(n * 0.27, n * 0.41), (n * 0.49, n * 0.23), (n * 0.49, n * 0.77), (n * 0.27, n * 0.59)], fill=white)
    for radius in (0.13, 0.235, 0.34):
        r, cx = n * radius, n * 0.49
        d.arc((cx - r, mid - r, cx + r, mid + r), -48, 48, fill=white, width=int(n * 0.05))
    return icon.resize((SIZE, SIZE), Image.Resampling.LANCZOS)


if __name__ == "__main__":
    draw().save(Path(__file__).resolve().parents[1] / "release/icon.png", optimize=True)
