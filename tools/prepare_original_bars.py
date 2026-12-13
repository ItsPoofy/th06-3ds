"""Render the OG screen mode's side bars and banner labels.

The bars sit left and right of the half-scale PC frame on the 400x240 top
screen. Each graphic set has its own sheet: a Sozaijiten texture reduced to
luminance and mapped onto that set's frame tile colour, a carved banner, and
the stage and difficulty labels drawn over the right banner at runtime.
Sheet layout must match src/platform/3ds/gameplay/OriginalBars.cpp.
"""
import argparse
from dataclasses import dataclass
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageOps

ROOT = Path(__file__).resolve().parents[1]
RESOURCES = ROOT / 'tools/converter/resources'

SHEET_SIZE = 256
BAR_WIDTH, BAR_HEIGHT = 40, 240
LABEL_LEFT, LABEL_WIDTH, LABEL_HEIGHT = 2 * BAR_WIDTH, 16, 96
LABELS_PER_ROW = (SHEET_SIZE - LABEL_LEFT) // LABEL_WIDTH
STAGE_LABELS = ['STAGE1', 'STAGE2', 'STAGE3', 'STAGE4', 'STAGE5', 'STAGE6', 'STAGEEX']
DIFFICULTY_LABELS = ['EASY', 'NORMAL', 'HARD', 'LUNATIC', 'EXTRA']

# Banner rectangle inside a bar, and the title column on the left banner.
BANNER = (8, 12, 31, 227)
TITLE, TITLE_TOP, TITLE_SIZE, TITLE_STEP = '東方紅魔郷', 68, 16, 21
LABEL_SIZE, LABEL_STEP = 12, 13
# Glyph centre inside a label strip. OriginalBars.cpp places strips 12 pixels into the
# right bar, so this lands on the banner's centre column at 19.5.
LABEL_CENTER = 7.5
# Ornaments on the left banner around the title, and the divider on the right banner.
TITLE_ORNAMENTS = (54, 184)
DIVIDER_Y = 120
# Edge shadow cast by the frame onto the bar, in pixels.
SEAM_SHADOW = 5


@dataclass
class Palette:
    tile: tuple        # mean colour of the frame tile, front.png sprite 5
    seam_dark: tuple
    seam_light: tuple
    recess: tuple      # RGBA banner field
    bevel_dark: tuple
    bevel_light: tuple
    ornament: tuple
    text: tuple        # (top, bottom) gradient
    accent: tuple      # difficulty gradient


@dataclass
class Material:
    source: Path
    scale: float       # source pixels to screen pixels
    rotate: bool       # turn landscape sources upright
    contrast: float    # luminance spread mapped onto the tile colour


PALETTES = {
    'og': Palette((41.4, 41.7, 57.0), (20, 20, 30), (64, 65, 86), (14, 14, 24, 120), (16, 16, 26), (74, 75, 98),
                  (96, 98, 124), ((255, 255, 255), (150, 152, 172)), ((255, 170, 170), (176, 40, 56))),
    'retexture': Palette((14.0, 17.0, 28.0), (3, 4, 9), (34, 40, 60), (2, 3, 8, 150), (2, 3, 8), (40, 47, 70),
                         (58, 66, 96), ((255, 255, 255), (128, 138, 168)), ((255, 160, 160), (170, 30, 46))),
}


def scaled_source(material):
    image = Image.open(material.source).convert('RGB')
    if material.rotate:
        image = image.transpose(Image.Transpose.ROTATE_90)
    width, height = image.size
    image = image.resize((round(width * material.scale), round(height * material.scale)), Image.Resampling.LANCZOS)
    if image.height < BAR_HEIGHT:
        # Stack mirrored copies so the strip has no hard seam.
        tall = Image.new('RGB', (image.width, image.height * 3))
        for index in range(3):
            tall.paste(image if index % 2 == 0 else ImageOps.flip(image), (0, index * image.height))
        image = tall
    return image


def bar(source, material, palette, right):
    x0 = source.width - BAR_WIDTH - 8 if right else 8
    y0 = max(0, (source.height - BAR_HEIGHT) // 2)
    luminance = np.asarray(source.crop((x0, y0, x0 + BAR_WIDTH, y0 + BAR_HEIGHT)).convert('L'), np.float32)
    low, middle, high = np.percentile(luminance, [4, 50, 96])
    spread = np.clip((luminance - middle) / max(high - low, 1) * 2, -1.4, 1.4)
    pixels = np.array(palette.tile, np.float32) + spread[..., None] * material.contrast * np.array([1, 1, 1.12])
    distance = np.arange(BAR_WIDTH, dtype=np.float32)
    if not right:
        distance = distance[::-1]
    pixels *= (1 - 0.28 * np.clip(1 - distance / SEAM_SHADOW, 0, 1))[None, :, None]
    edge = 0 if right else BAR_WIDTH - 1
    inner = edge + 1 if right else edge - 1
    pixels[:, edge] = palette.seam_dark
    pixels[:, inner] = palette.seam_light
    return Image.fromarray(np.clip(pixels, 0, 255).astype(np.uint8), 'RGB').convert('RGBA')


def diamond(draw, cx, cy, radius, fill):
    draw.polygon([(cx, cy - radius), (cx + radius * 0.7, cy), (cx, cy + radius), (cx - radius * 0.7, cy)], fill=fill)


def banner(image, palette):
    left, top, right, bottom = BANNER
    layer = Image.new('RGBA', image.size)
    draw = ImageDraw.Draw(layer)
    draw.rectangle(BANNER, fill=palette.recess)
    draw.line((left, top, right, top), fill=palette.bevel_dark)
    draw.line((left, top, left, bottom), fill=palette.bevel_dark)
    draw.line((right, top + 1, right, bottom), fill=palette.bevel_light)
    draw.line((left + 1, bottom, right, bottom), fill=palette.bevel_light)
    cx = (left + right) / 2
    for cy in (top, bottom):
        diamond(draw, cx, cy, 4.5, palette.bevel_dark)
        diamond(draw, cx, cy, 3, palette.ornament)
    image.alpha_composite(layer)
    return cx


def vertical_text(image, text, cx, top, size, step, colours, font):
    """Stacked glyphs with a vertical gradient and a dark outline, like the HUD labels."""
    top_colour, bottom_colour = colours
    for index, glyph in enumerate(text):
        y = top + index * step
        outline = Image.new('L', image.size)
        ImageDraw.Draw(outline).text((cx, y), glyph, font=font, anchor='mt', fill=255, stroke_width=1)
        face = Image.new('L', image.size)
        ImageDraw.Draw(face).text((cx, y), glyph, font=font, anchor='mt', fill=255)
        shadow = Image.new('RGBA', image.size, (12, 12, 20, 255))
        shadow.putalpha(outline)
        image.alpha_composite(shadow)
        gradient = Image.new('RGBA', image.size)
        draw = ImageDraw.Draw(gradient)
        for row in range(size + 2):
            t = row / (size + 1)
            colour = tuple(round(top_colour[c] * (1 - t) + bottom_colour[c] * t) for c in range(3))
            draw.line((0, y + row, image.width, y + row), fill=colour + (255,))
        gradient.putalpha(ImageChops.multiply(face, gradient.getchannel('A')))
        image.alpha_composite(gradient)


def label(text, colours, font):
    strip = Image.new('RGBA', (LABEL_WIDTH, LABEL_HEIGHT))
    top = (LABEL_HEIGHT - len(text) * LABEL_STEP) // 2
    vertical_text(strip, text, LABEL_CENTER, top, LABEL_SIZE, LABEL_STEP, colours, font)
    return strip


def sheet(material, palette, font_path):
    from PIL import ImageFont
    title_font = ImageFont.truetype(str(font_path), TITLE_SIZE)
    label_font = ImageFont.truetype(str(font_path), LABEL_SIZE)
    source = scaled_source(material)
    result = Image.new('RGBA', (SHEET_SIZE, SHEET_SIZE))

    left = bar(source, material, palette, right=False)
    cx = banner(left, palette)
    vertical_text(left, TITLE, cx, TITLE_TOP, TITLE_SIZE, TITLE_STEP, palette.text, title_font)
    draw = ImageDraw.Draw(left)
    for cy in TITLE_ORNAMENTS:
        diamond(draw, cx, cy, 2.5, palette.ornament)
    result.paste(left, (0, 0))

    right = bar(source, material, palette, right=True)
    cx = banner(right, palette)
    diamond(ImageDraw.Draw(right), cx, DIVIDER_Y, 2.5, palette.ornament)
    result.paste(right, (BAR_WIDTH, 0))

    labels = [label(text, palette.text, label_font) for text in STAGE_LABELS]
    labels += [label(text, palette.accent, label_font) for text in DIFFICULTY_LABELS]
    for index, strip in enumerate(labels):
        row, column = divmod(index, LABELS_PER_ROW)
        result.alpha_composite(strip, (LABEL_LEFT + column * LABEL_WIDTH, row * LABEL_HEIGHT))
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument('sozaijiten', type=Path, help='Folder containing the Sozaijiten JPEG640 trees')
    parser.add_argument('--font', type=Path, default=RESOURCES / 'japanese-font.otf')
    args = parser.parse_args()

    def find(name):
        return next(args.sozaijiten.rglob(f'{name}_L.jpg'))

    # CB077: asanoha lattice katazome (Vol. 51). CS049: damask, large motif (Vol. 66).
    materials = {
        'og': Material(find('CB077'), 0.38, True, 8.0),
        'retexture': Material(find('CS049'), 0.22, False, 6.5),
    }
    for name, material in materials.items():
        output = RESOURCES / ('original-bars.png' if name == 'og' else 'original-bars-retexture.png')
        sheet(material, PALETTES[name], args.font).save(output)
        print('wrote', output)


if __name__ == '__main__':
    main()
