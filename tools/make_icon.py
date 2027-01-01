#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-only
# Copyright (C) 2026 giacintop89
"""Draws Apps/BrickTable/icon.png (needs Pillow).

Format of the TrimUI Brick Pro apps: 300x300, transparent, a rounded tile of 200 in the middle.
The symbol is the frames of a wavetable seen in perspective, from sine to square."""
import math
from pathlib import Path
from PIL import Image, ImageDraw, ImageFilter

S = 4                                   # oversampling
SIZE, TILE, CURVE = 300 * S, 200 * S, 5.2
WAVES, ACROSS, HIGH, STROKE = 4, 108, 21, 9
STEP_X, STEP_Y = 12, 27


def mix(a, b, t):
    return tuple(round(x + (y - x) * t) for x, y in zip(a, b))


def tile():
    points = []
    for i in range(720):
        c, s = math.cos(i * math.pi / 360), math.sin(i * math.pi / 360)
        points.append(tuple(SIZE / 2 + TILE / 2 * math.copysign(abs(v) ** (2 / CURVE), v) for v in (c, s)))
    mask = Image.new('L', (SIZE, SIZE))
    ImageDraw.Draw(mask).polygon(points, fill=255)
    return mask


def shade():
    column = Image.new('RGB', (1, SIZE))
    for y in range(SIZE):
        column.putpixel((0, y), mix((58, 70, 78), (17, 20, 23), min(1, max(0, (y - 50 * S) / TILE))))
    return column.resize((SIZE, SIZE))


def wave(n):
    """0: in front, a sine. At the back almost a square."""
    sharp = 1 + n * 1.3
    left = 150 - (ACROSS + STEP_X * (WAVES - 1)) / 2 + n * STEP_X
    base = 150 + STEP_Y * (WAVES - 1) / 2 - n * STEP_Y
    line = []
    for i in range(ACROSS * S + 1):
        t = i / (ACROSS * S)
        value = math.tanh(sharp * math.sin(2 * math.pi * t)) / math.tanh(sharp)
        line.append(((left + t * ACROSS) * S, (base - value * HIGH) * S))
    return line


def main():
    mask, back = tile(), shade()
    symbol = Image.new('RGBA', (SIZE, SIZE))
    for n in reversed(range(WAVES)):
        line, far = wave(n), n / (WAVES - 1)
        cover = Image.new('L', (SIZE, SIZE))  # each frame covers those behind it, with a margin
        draw = ImageDraw.Draw(cover)
        for x, y in line[::3]:
            r = (STROKE / 2 + 3.5) * S
            draw.ellipse((x - r, y - r, x + r, y + r), fill=255)
        symbol.paste((0, 0, 0, 0), (0, 0), cover)
        draw = ImageDraw.Draw(symbol)
        shade_of = mix((190, 245, 110), (38, 150, 140), far)
        for x, y in line:
            r = STROKE / 2 * S
            draw.ellipse((x - r, y - r, x + r, y + r), fill=shade_of + (255,))
    shadow = Image.new('RGBA', (SIZE, SIZE))
    shadow.paste((0, 0, 0, 150), (3 * S, 5 * S), symbol.getchannel('A'))
    shadow = shadow.filter(ImageFilter.GaussianBlur(4 * S))
    face = Image.alpha_composite(Image.alpha_composite(back.convert('RGBA'), shadow), symbol)
    icon = Image.new('RGBA', (SIZE, SIZE))
    icon.paste(face, (0, 0), mask)
    out = Path(__file__).resolve().parents[1] / 'Apps/BrickTable/icon.png'
    icon.resize((300, 300), Image.BOX).save(out, optimize=True)
    print(out)


if __name__ == '__main__':
    main()
