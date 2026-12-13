"""Render gameplay stage indicators at their native display size."""
import argparse
import json
from pathlib import Path

import numpy as np
from PIL import Image

from render_ui_label import render_label
from texture_format import decode_texture
from ui_text_styles import STYLES, label_settings

ROOT = Path(__file__).resolve().parents[1]
RESOURCES = ROOT / 'tools/converter/resources'
STAGE_FONT_SIZE = STYLES['stage_status'].size


def stage_profile(atlas, positions, difficulty):
    x, y, width, height = positions[f'Stage 1.difficulty{difficulty}']
    pixels = np.asarray(atlas.crop((x, y, x + width, y + height)))
    profile = []
    for row in pixels:
        face = row[(row[:, 3] > 240) & (row[:, :3].max(1) > 180)]
        if len(face):
            profile.append(tuple(int(channel) for channel in np.median(face[:, :3], axis=0)))
    return profile


def prepare(font, title01):
    atlas = Image.open(RESOURCES / 'selection-en.png').convert('RGBA')
    positions = json.loads((RESOURCES / 'selection-en.json').read_text(encoding='utf-8'))
    output = Image.new('RGBA', (512, 512))
    for difficulty in range(5):
        profile = stage_profile(atlas, positions, difficulty)
        for stage in range(1, 8):
            image = render_label(f'Stage {stage}', font, title01, STAGE_FONT_SIZE, 1, 0, profile=profile)[0]
            if image.width > 64 or image.height > 24:
                raise ValueError('Stage indicator exceeds its 64 by 24 pixel cell')
            pixels = np.asarray(image)
            _, columns = np.where((pixels[:, :, 3] > 128) & (pixels[:, :, :3].max(2) > 32))
            ink_center = (int(columns.min()) + int(columns.max()) + 1) / 2
            left = round(32 - ink_center)
            output.paste(image, ((stage - 1) * 64 + left, difficulty * 24))
    entries = []
    for difficulty, text in enumerate(('Easy', 'Normal', 'Hard', 'Lunatic', 'Extra')):
        entries.append((f'difficulty{difficulty}', render_label(
            text, font, title01, **label_settings('stage_status'), profile=stage_profile(atlas, positions, difficulty))[0], 0))
        entries.append((f'card-difficulty{difficulty}', render_label(
            text, font, title01, **label_settings('difficulty_card'), profile=stage_profile(atlas, positions, difficulty))[0], 0))
    labels = {'high': 'HiScore', 'score': 'Score', 'player': 'Player', 'bomb': 'Bomb',
              'power': 'Power', 'graze': 'Graze', 'points': 'Point', 'rank': 'Rank', 'max': 'MAX'}
    from PIL import ImageFont
    glyph_font = RESOURCES/'dfpop1std-w5.otf'
    for size in (8, 10, 11, 12):
        face = ImageFont.truetype(str(glyph_font), size, layout_engine=ImageFont.Layout.BASIC)
        cap_top = face.getbbox('H')[1]
        for char in '0123456789.fps':
            image = render_label(char, glyph_font, title01, size, 1, 0)[0]
            offset = face.getbbox(char)[1] - cap_top
            aligned = Image.new('RGBA', (image.width, size+8))
            aligned.alpha_composite(image, (0, offset))
            image = aligned
            entries.append((f'char{ord(char)}-{size}', image, round(face.getlength(char))))
        if size in (8, 11, 12):
            for key, text in labels.items():
                entries.append((f'{key}-{size}', render_label(text, font, title01, size, 1, 0)[0], 0))
    source_hud = decode_texture(title01.parent.parent/'variants/en/ui/selection-atlas.bin')
    for name in ('hud-life-star', 'hud-bomb-star'):
        x, y, width, height = positions[name]
        star = source_hud.crop((x, y, x+width, y+height)).resize((11, 11), Image.Resampling.LANCZOS)
        entries.append((name, star, 11))
    x, y, shelf = 0, 128, 0
    metrics = []
    for name, image, advance in entries:
        if x + image.width > output.width:
            x, y, shelf = 0, y + shelf + 2, 0
        if y + image.height > output.height:
            raise ValueError('Native gameplay status atlas is full')
        output.paste(image, (x, y))
        pixels = np.asarray(image)
        rows, columns = np.where((pixels[:, :, 3] > 128) & (pixels[:, :, :3].max(2) > 32))
        center_x = (int(columns.min())+int(columns.max())+1)/2
        center_y = (int(rows.min())+int(rows.max())+1)/2
        metrics.append((name, x, y, image.width, image.height, advance, center_x, center_y))
        x += image.width + 2
        shelf = max(shelf, image.height)
    lines = ['#pragma once', 'namespace CtrGameplayStatusAssets {',
             'struct Label {const char* name;int x,y,w,h,advance;float inkCenterX,inkCenterY;};', 'inline constexpr Label labels[]={']
    lines += ['{"%s",%d,%d,%d,%d,%d,%.1ff,%.1ff},' % entry for entry in metrics]
    lines += ['};', '}', '']
    (ROOT/'assets/gameplay_status.hpp').write_text('\n'.join(lines), encoding='utf-8')
    output.save(RESOURCES / 'gameplay-status.png')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('font', type=Path, help='DFPPOPCorn-W12 (popw12.ttf)')
    parser.add_argument('title01', type=Path)
    args = parser.parse_args()
    prepare(args.font, args.title01)
