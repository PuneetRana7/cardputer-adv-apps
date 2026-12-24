#!/usr/bin/env python3
"""Draws the scenes of apps/<id>/tools/screens/sim.cpp into one PNG, without a browser (needs Pillow and Courier New).
Usage: ./sim > scenes.js; render-screens.py scenes.js out.png [scene ...]"""
import json, re, sys
from PIL import Image, ImageDraw, ImageFont
src, out, *pick = sys.argv[1:]
txt = open(src, encoding='utf-8').read()
scenes = json.loads(txt[txt.index('['):txt.rindex(']') + 1])
FONTS = ['/System/Library/Fonts/Supplemental/Courier New.ttf', 'cour.ttf', 'DejaVuSansMono.ttf']

def font(px, cache={}):
    if px not in cache:
        for f in FONTS:
            try: cache[px] = ImageFont.truetype(f, px); break
            except OSError: pass
    return cache[px]

def col(c): return ((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)

def draw(cmds):
    im = Image.new('RGB', (240, 135)); d = ImageDraw.Draw(im)
    for k, *a in cmds:
        if k == 'c': d.rectangle((0, 0, 240, 135), fill=col(a[0]))
        elif k == 'f':
            if a[2] > 0 and a[3] > 0: d.rectangle((a[0], a[1], a[0] + a[2] - 1, a[1] + a[3] - 1), fill=col(a[4]))
        elif k == 'r': d.rectangle((a[0], a[1], a[0] + a[2] - 1, a[1] + a[3] - 1), outline=col(a[4]))
        elif k == 'l': d.line(a[:4], fill=col(a[4]))
        elif k == 'fc': d.ellipse((a[0] - a[2], a[1] - a[2], a[0] + a[2], a[1] + a[2]), fill=col(a[3]))
        elif k == 'dc': d.ellipse((a[0] - a[2], a[1] - a[2], a[0] + a[2], a[1] + a[2]), outline=col(a[3]))
        elif k == 'ft': d.polygon(a[:6], fill=col(a[6]))
        elif k == 't':
            x, y, sz, fg, bg, s = a
            if bg != 1: d.rectangle((x, y, x + 6 * sz * len(s) - 1, y + 8 * sz - 1), fill=col(bg))
            for i, ch in enumerate(s):
                d.text((x + i * 6 * sz, y + 7 * sz), ch, font=font(10 * sz), fill=col(fg), anchor='ls')
        else: sys.exit(f'unknown command {k}')
    return im.resize((480, 270), Image.NEAREST)

if pick:
    byname = {s['name']: s for s in scenes}; scenes = [byname[p] for p in pick]
rows = (len(scenes) + 1) // 2
page = Image.new('RGB', (1028, 20 + rows * 294), (26, 26, 24))
for i, s in enumerate(scenes):
    x, y = 20 + i % 2 * 504, 20 + i // 2 * 294
    page.paste((51, 51, 51), (x, y, x + 484, y + 274)); page.paste(draw(s['cmds']), (x + 2, y + 2))
page.save(out, optimize=True)
