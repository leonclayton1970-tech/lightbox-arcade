#!/usr/bin/env python3
"""Turn the Megrim typeface (art/fonts, SIL Open Font License) into the tables of letters the games draw: build/font.h.
Three sizes: 26 pixels for the scoreboard, 40 for messages and the menu, 110 for names and countdowns.
Pillow's ImageFont: https://pillow.readthedocs.io/en/stable/reference/ImageFont.html"""
import os
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__)); ALL = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ.:,'-!?+/"
SIZES = [(26, ALL), (40, ALL), (110, " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ")]
out = ['// made by tools/font.py from art/fonts/Megrim.ttf: do not edit',
       'typedef struct { unsigned char ch; unsigned int off; unsigned char w, h; signed char ox, oy; unsigned char adv; } Glyph;']
for n, (size, chars) in enumerate(SIZES):
    font = ImageFont.truetype(os.path.join(HERE, '..', 'art', 'fonts', 'Megrim.ttf'), size); data, rows = [], []
    for ch in dict.fromkeys(chars):
        adv = int(round(font.getlength(ch))); box = font.getbbox(ch) if ch != ' ' else (0, 0, 0, 0)
        w, h = box[2] - box[0], box[3] - box[1]
        if w > 0 and h > 0:
            im = Image.new('L', (w, h), 0); ImageDraw.Draw(im).text((-box[0], -box[1]), ch, font=font, fill=255); px = list(im.getdata())
        else: px = []; w = h = 0
        assert w < 256 and h < 256 and -128 <= box[0] < 128 and -128 <= box[1] < 128 and adv < 256
        rows.append((ord(ch), len(data), w, h, box[0], box[1], adv)); data += px
    out.append('static const Glyph GLYPH%d[] = {' % n); out += ['  { %d, %d, %d, %d, %d, %d, %d },' % r for r in rows]; out.append('};')
    out.append('static const unsigned char FONT%d[] = {%s};' % (n, ','.join(map(str, data))))
    print('font: %d pixels, %d letters, %d bytes' % (size, len(rows), len(data)))
os.makedirs(os.path.join(HERE, '..', 'build'), exist_ok=True)
open(os.path.join(HERE, '..', 'build', 'font.h'), 'w').write('\n'.join(out) + '\n')
