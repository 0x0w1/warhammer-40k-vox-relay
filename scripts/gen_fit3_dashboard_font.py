#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Rasterize the dashboard's JetBrains Mono glyph subsets for LVGL at native pixel sizes."""
from pathlib import Path
import struct
import zlib
from math import sin, cos, radians
from preview_fit3_signal import signal_masks, alert_masks, quick_masks
from fit3_pack import pack_block
from fit3_rites_art import masks, utility_masks

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
FONT = ROOT / 'build/fonts/JetBrainsMono.ttf'


def faces():
    """(name, pixel size, characters) of every table in dw_ui.bin, in FONT_* order."""
    digits = '0123456789'
    faces = [('TIME', 64, digits + ':-'), ('STEPS', 28, digits + ','),
             ('VALUE', 26, digits + '~.:-'), ('SMALL', 20, digits + ' :.%~-kmAMPJanFebMarAprMayJunJulAugSepOctNovDec')]
    normal = ''.join(map(chr, range(32,127)))+'°'
    faces += [('MENU',17,normal+'×÷'), ('TITLE',18,normal), ('INFO',15,normal),
              ('TIMER',46,digits+':'), ('WATCH',51,digits+':'), ('FRACTION',31,digits+'.:'),
              ('TEMP',56,digits+'-°'), ('TRACK',21,normal), ('FIND',23,'READYING OFL'),
              ('TINY',13,digits+':-'), ('RITES',16,'/ RITESOFAC>'), ('ART',0,''),
              ('LARGE',36,digits+':,.+-'), ('TOTAL',43,digits+','),
              ('KEY',22, digits+'AC+-.%=×÷±'), ('LAPHEAD',17,'LAP HISTORYBCK'), ('LAPNUM',15,digits+'LAP :.'),
              ('LAPTIME',34,digits+':.'), ('LAPSPLIT',19,digits+':.'), ('UTILITY',0,''), ('PERCENT',44,digits+'%-'),
              ('STATUS',17,normal), ('HOUR',19,digits+':'), ('PIN',22,digits+'Disconnected'), ('SIGNAL',0,''), ('BPM',54,digits+'-'), ('SCORE',46,digits+'-:'), ('BODY',19,normal), ('ALARMTIME',44,digits+': AMP'), ('ALERTRING',0,''), ('QUICK',0,''), ('QUICKTEXT',15,normal), ('QUICKTIME',23,digits+':'), ('CALLER',25,normal), ('REST',37,digits+'h m'), ('CAPTION',14,normal)]
    return faces


def generate(binary=False):
    data = bytearray()
    lines = ['/* Generated JetBrains Mono and RITES masks. See third_party/JetBrainsMono-OFL.txt. */']
    records = []
    for name, size, chars in faces():
        font = ImageFont.truetype(str(FONT), size or 16)
        if not name.startswith("LAP") and name not in ("PERCENT","STATUS","HOUR","PIN","BPM","SCORE","BODY","ALARMTIME","QUICKTEXT","QUICKTIME","CALLER","REST","CAPTION"): font.set_variation_by_axes([700])
        metrics, bitmap = [], []
        for ch in sorted(set(chars)):
            left, top, right, bottom = font.getbbox(ch, anchor='ls')
            width, height = right - left, bottom - top
            metrics.append((ord(ch), round(font.getlength(ch)), width, height, left, -bottom, len(bitmap)))
            if width and height:
                image = Image.new('L', (width, height))
                ImageDraw.Draw(image).text((-left, -top), ch, font=font, anchor='ls', fill=255)
                # Keep the advance and baseline while removing fully transparent margins.
                box = image.point(lambda value: value >> 4).getbbox()
                if box:
                    image = image.crop(box)
                    width, height = image.size
                    metrics[-1] = (ord(ch), round(font.getlength(ch)), width, height,
                                   left + box[0], -top - box[3], len(bitmap))
                pixels = image.tobytes() + b'\0'
                bitmap.extend((pixels[i] & 0xf0) | (pixels[i+1] >> 4) for i in range(0, width * height, 2))
        if not size:
            for index, (key, image) in enumerate(masks() if name=="ART" else quick_masks() if name=="QUICK" else alert_masks() if name=="ALERTRING" else signal_masks() if name=="SIGNAL" else utility_masks()):
                assert index+33 < 127
                # Contiguous rows, MSB first, as required by LVGL's font renderer.
                lines.append(f'#define ART_{key} {index+33}')
                metrics.append((index+33,image.width,image.width,image.height,0,0,len(bitmap)))
                bits = list(image.getdata()) + [0]*7
                bitmap.extend(sum(bool(bits[i+k]) << (7-k) for k in range(8)) for i in range(0,image.width*image.height,8))
        asc = max(m[3] + m[5] for m in metrics)
        desc = max(-m[5] for m in metrics)
        if name=="BODY": asc, desc = 21, 6
        start = len(data)
        for row in metrics:
            data.extend(struct.pack('<4B2bH',*row))
        data.extend(bitmap)
        if len(data)%2: data.append(0)
        lines.append(f'#define FONT_{name} {len(records)}')
        raw = bytes(data[start:])
        # Compress the temperature numerals as well as the masks to free
        # room before dw_views.bin. Keep in-place expansion bounded.
        if not size or name in ("TEMP", "MENU"):
            packed, gap = pack_block(raw)
            if gap + len(packed) <= len(raw):
                data[start:] = packed
        records.append((start, zlib.crc32(raw), len(raw), len(metrics),
                        asc+desc, desc, 4 if size else 1, len(data)-start))
    # Validate each descriptor before using its length or seeking to its pixels.
    lines.append(f"#define FONT_INDEX {len(data)}")
    lines.append("static const u32 FONT_RECORD_CRC[] = {")
    # Four descriptors per CRC bounds the loader stack cost to 64 bytes.
    for i in range(0,len(records),4):
        entry = b''.join(struct.pack("<IIH4BH", *r) for r in records[i:i+4]).ljust(64,b'\0')
        lines.append(f"    {zlib.crc32(entry)}u,")
        data.extend(entry)
    lines.append('};')
    lines.append('static const u8 tick_xy[61][2] = {')
    for a in range(120,421,5):
        lines.append('    {%d,%d},' % (120+round(96*cos(radians(a))),165+round(96*sin(radians(a)))))
    lines.append('};')
    return bytes(data) if binary else '\n'.join(lines) + '\n'
