#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Rasterize the dashboard's JetBrains Mono glyph subsets for LVGL at native pixel sizes."""
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FONT = ROOT / 'build/fonts/JetBrainsMono.ttf'


def generate():
    digits = '0123456789'
    faces = [('TIME', 64, digits + ':-'), ('STEPS', 28, digits + ','),
             ('VALUE', 26, digits + '~.-'), ('SMALL', 20, digits + ' :.%~-kmAMPJanFebMarAprMayJunJulAugSepOctNovDec')]
    lines = ['/* Generated JetBrains Mono glyphs. License: third_party/JetBrainsMono-OFL.txt */']
    for name, size, chars in faces:
        font = ImageFont.truetype(str(FONT), size)
        font.set_variation_by_axes([700])
        metrics, bitmap = [], []
        for ch in sorted(set(chars)):
            left, top, right, bottom = font.getbbox(ch, anchor='ls')
            width, height = right - left, bottom - top
            metrics.append((ord(ch), round(font.getlength(ch)), width, height, left, -bottom, len(bitmap)))
            if width and height:
                image = Image.new('L', (width, height))
                ImageDraw.Draw(image).text((-left, -top), ch, font=font, anchor='ls', fill=255)
                pixels = image.tobytes() + b'\0'
                bitmap.extend((pixels[i] & 0xf0) | (pixels[i+1] >> 4) for i in range(0, width * height, 2))
        lines.append(f'static const SmoothGlyph {name}_METRICS[] = {{')
        lines.extend('    {%s},' % ','.join(map(str, row)) for row in metrics)
        lines.append('};')
        lines.append(f'static const u8 {name}_PIXELS[] = {{')
        lines.extend('    ' + ','.join(f'0x{x:02x}' for x in bitmap[i:i+20]) + ',' for i in range(0, len(bitmap), 20))
        lines.append('};')
        asc = max(m[3] + m[5] for m in metrics)
        desc = max(-m[5] for m in metrics)
        lines.append(f'static const SmoothFont UI_{name} = {{{{.glyph=smooth_glyph, .bitmap=smooth_bitmap, .line_height={asc+desc}, .base_line={desc}}}, {name}_METRICS, {name}_PIXELS, {len(metrics)}}};')
    return '\n'.join(lines) + '\n'
