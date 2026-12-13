"""Match Rank's ink height and baseline to the native HUD labels."""
import argparse
import json
from pathlib import Path

import numpy as np
from ui_text_styles import STYLES
from PIL import Image, ImageDraw, ImageFilter, ImageFont

ROOT = Path(__file__).resolve().parents[1]
RESOURCES = ROOT/'tools/converter/resources'


def prepare(font):
    positions = json.loads((RESOURCES/'selection-en.json').read_text(encoding='utf-8'))
    x, y, width, height = positions['hud-points']
    reference = np.asarray(Image.open(RESOURCES/'selection-en.png').convert('RGBA'))[y:y+height, x:x+width]
    profile = []
    known_rows = []
    for index, row in enumerate(reference):
        face = row[(row[:, 3] > 200) & (row[:, :3].max(1) > 127)]
        profile.append(face[:, :3].max(0) if len(face) else None)
        if len(face):
            known_rows.append(index)
    for index, color in enumerate(profile):
        if color is None:
            profile[index] = profile[min(known_rows, key=lambda row: abs(row-index))]
    native_font = ImageFont.truetype(str(font), STYLES['hud_rank'].size, layout_engine=ImageFont.Layout.BASIC)
    mask = Image.new('L', (48, 16))
    ImageDraw.Draw(mask).text((3, 0), 'Rank', font=native_font, fill=255)
    coverage = np.asarray(mask).astype(float)/255
    outline = np.asarray(mask.filter(ImageFilter.MaxFilter(3))).astype(float)/255
    colors = np.repeat(np.asarray(profile)[:, None, :], 48, axis=1)
    rgb = colors*coverage[:, :, None]/np.maximum(outline[:, :, None], 1e-6)
    pixels = np.dstack([rgb, outline*255]).round().clip(0, 255).astype(np.uint8)
    image = Image.fromarray(pixels, 'RGBA')
    for language in ('en', 'jp'):
        positions = json.loads((RESOURCES/f'selection-{language}.json').read_text(encoding='utf-8'))
        x, y, width, height = positions['hud-rank']
        tile = Image.new('RGBA', (width, height))
        tile.paste(image, (0, 0))
        path = RESOURCES/f'selection-{language}.png'
        atlas = Image.open(path).convert('RGBA')
        atlas.paste(tile, (x, y))
        atlas.save(path)


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('font', type=Path)
    args = parser.parse_args()
    prepare(args.font)
