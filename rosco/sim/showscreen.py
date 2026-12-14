#!/usr/bin/env python3
"""showscreen.py SCREEN [PNG] - print a Xosera screen saved by r1sim -x, and draw it"""
import sys
L = open(sys.argv[1]).read().split("\n")
w, h = map(int, L[0].split())
pal = [int(x, 16) for x in L[1].split()]
rows = [[int(x, 16) for x in l.split()] for l in L[2:2 + h]]
for r in rows:
    print("|" + "".join(chr(c & 255) if 32 <= c & 255 < 127 else "." for c in r) + "|")
if len(sys.argv) > 2:
    from PIL import Image, ImageDraw, ImageFont
    import glob
    rgb = [((p >> 8 & 15) * 17, (p >> 4 & 15) * 17, (p & 15) * 17) for p in pal]
    im = Image.new("RGB", (w * 8, h * 16)); d = ImageDraw.Draw(im)
    fonts = glob.glob("/usr/share/fonts/**/*Mono-Regular.ttf", recursive=True) + glob.glob("/usr/share/fonts/**/*Mono.ttf", recursive=True)
    font = ImageFont.truetype(fonts[0], 12) if fonts else ImageFont.load_default()
    for y, r in enumerate(rows):
        for x, c in enumerate(r):
            d.rectangle((x * 8, y * 16, x * 8 + 7, y * 16 + 15), fill=rgb[c >> 12])
            if c & 255 != 32: d.text((x * 8, y * 16), chr(c & 255), fill=rgb[c >> 8 & 15], font=font)
    im.save(sys.argv[2])
