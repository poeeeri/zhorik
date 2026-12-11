"""Pack assets/zhurik.png into the firmware's RGB565 sprite arrays."""

from pathlib import Path

from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SIZE = 52
HEADER_RGB = (16, 44, 66)  # ZHURIK_HEADER_BG, expanded from RGB565
FRAMES = ('IDLE', 'ANSWER', 'BLINK')

with Image.open(ROOT / 'assets/zhurik.png') as source:
    atlas = source.convert('RGBA')
if atlas.size != (SIZE * len(FRAMES), SIZE):
    raise ValueError(f'Expected a horizontal {SIZE * len(FRAMES)}x{SIZE} sprite sheet')

header = [
    '#pragma once',
    '// Generated from assets/zhurik.png by tools/generate_sprites.py.',
    f'constexpr int ZHURIK_SIZE = {SIZE};',
    'constexpr uint16_t ZHURIK_HEADER_BG = 0x1168;',
]
for index, name in enumerate(FRAMES):
    frame = atlas.crop((index * SIZE, 0, (index + 1) * SIZE, SIZE))
    opaque = Image.new('RGBA', frame.size, (*HEADER_RGB, 255))
    opaque.alpha_composite(frame)
    pixels = []
    for y in range(SIZE):
        for x in range(SIZE):
            r, g, b, _ = opaque.getpixel((x, y))
            pixels.append((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3))
    header.append(f'static const uint16_t ZHURIK_{name}[] PROGMEM = {{')
    for offset in range(0, len(pixels), 13):
        header.append('    ' + ', '.join(f'0x{pixel:04X}' for pixel in pixels[offset:offset + 13]) + ',')
    header.append('};')

(ROOT / 'src/zhurik_sprites.h').write_text('\n'.join(header) + '\n', encoding='ascii')
