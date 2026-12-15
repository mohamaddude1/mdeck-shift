#!/usr/bin/env python3
"""release/icon.png: 256x256 RGBA, original MDeck artwork.

Dark tile, MDECK wordmark, shift-lamp dots and SHIFT label, drawn
from primitives with PIL. No third-party badge or artwork is pasted
or reproduced. Regenerate: python3 tools/make_icon.py
"""
import os
from PIL import Image, ImageDraw, ImageFont
APP = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
img = Image.new("RGBA", (256, 256), (0, 0, 0, 0)); d = ImageDraw.Draw(img)
d.rounded_rectangle([8, 8, 248, 248], 44, fill=(16, 20, 28, 255),
                    outline=(70, 90, 120, 255), width=4)
# Original MDeck mark: three ascending vertical bars, blue/amber/red.
for i, (h, c) in enumerate([(26, (77, 163, 221, 255)),
                            (37, (255, 85, 0, 255)),
                            (48, (225, 29, 72, 255))]):
    x = 34 + i * 20
    d.rounded_rectangle([x, 66 - h, x + 13, 66], 5, fill=c)
try:
    big = ImageFont.truetype(
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 84)
    font = ImageFont.truetype(
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 34)
    word = ImageFont.truetype(
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf", 30)
except OSError:
    big = font = word = ImageFont.load_default()
d.text((162, 42), "MDECK", font=word, fill=(230, 238, 248, 255),
       anchor="mm")
cols = [(77, 163, 221, 255)] * 3 + [(255, 180, 0, 255)] * 2 + \
       [(235, 50, 50, 255)]
for i, c in enumerate(cols):
    cx = 44 + i * 34; d.ellipse([cx - 13, 86, cx + 13, 112], fill=c)
d.text((128, 156), "--", font=big, fill=(230, 238, 248, 255),
       anchor="mm")
d.text((128, 216), "SHIFT", font=font, fill=(230, 238, 248, 255),
       anchor="mm")
out = os.path.join(APP, "release", "icon.png")
img.save(out)  # PNG, non-interlaced by default
print(out, os.path.getsize(out), "bytes")
