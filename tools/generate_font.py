"""Generate the included pixel font from DejaVu Sans Mono; optional rebuild tool."""
import sys
from PIL import Image, ImageDraw, ImageFont

font = ImageFont.truetype(sys.argv[1], 13)
points = list(range(32, 127)) + [0x401] + list(range(0x410, 0x450)) + [0x451]
print('#pragma once\n// Derived from DejaVu Sans Mono. See FONT-LICENSE.txt.')
print('static const uint8_t GLYPHS[][16] PROGMEM = {')
for n in points:
    im = Image.new('1', (8, 16))
    ImageDraw.Draw(im).text((0, 13), chr(n), font=font, fill=1, anchor='ls', stroke_width=0)
    rows = [sum((128 >> x) for x in range(8) if im.getpixel((x, y))) for y in range(16)]
    print('  {' + ', '.join(f'0x{b:02x}' for b in rows) + '},')
print('};')
