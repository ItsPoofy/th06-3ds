"""Render diagnostics options with the existing native menu style."""
import argparse
from pathlib import Path
from PIL import Image
from render_ui_label import render_label, STYLES

ROOT = Path(__file__).resolve().parents[1]
# TouhouCtr::Log categories, in Diagnostics page order.
LOG_CATEGORIES = ('Error', 'Startup', 'Lifecycle', 'Scene', 'Frame', 'GPU', 'Texture', 'Memory', 'Audio', 'Input',
                  'Replay', 'Timing')
LABELS = ('Diagnostics', 'Performance Log', 'Error', *(name + ' Log' for name in LOG_CATEGORIES))
ROW, COLUMN = 40, 256


def prepare(font, title01):
    rows = (len(LABELS) + 1) // 2
    sheet = Image.new('RGBA', (512, 512))
    assert rows * ROW <= sheet.height
    lines = ['#pragma once', '#include "ui_labels.hpp"', 'namespace CtrDiagnosticsAssets {',
             'inline constexpr CtrUiAssets::Label labels[]={']
    for index, text in enumerate(LABELS):
        tile, top, bottom = render_label(text, font, title01, **STYLES['option'])
        x, y = index // rows * COLUMN, index % rows * ROW
        assert tile.width <= COLUMN
        sheet.paste(tile, (x, y))
        lines.append(f'{{"{text}",{x},{y},{tile.width},{tile.height},{top},{bottom},"diagnostics"}},')
    lines += ['};', '}', '']
    sheet.save(ROOT/'tools/converter/resources/diagnostics-font.png')
    (ROOT/'assets/ui-font/diagnostics_labels.hpp').write_text('\n'.join(lines), encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('font', type=Path)
    parser.add_argument('title01', type=Path)
    args = parser.parse_args()
    prepare(args.font, args.title01)
