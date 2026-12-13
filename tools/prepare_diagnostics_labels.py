"""Render diagnostics options with the existing native menu style."""
import argparse
from pathlib import Path
from PIL import Image
from render_ui_label import render_label, STYLES

ROOT = Path(__file__).resolve().parents[1]


def prepare(font, title01):
    sheet = Image.new('RGBA', (512, 128))
    lines = ['#pragma once', '#include "ui_labels.hpp"', 'namespace CtrDiagnosticsAssets {',
             'inline constexpr CtrUiAssets::Label labels[]={']
    for index, text in enumerate(('Diagnostics', 'Performance Log', 'Error')):
        tile, top, bottom = render_label(text, font, title01, **STYLES['option'])
        y = index*40
        sheet.paste(tile, (0, y))
        lines.append(f'{{"{text}",0,{y},{tile.width},{tile.height},{top},{bottom},"diagnostics"}},')
    lines += ['};', '}', '']
    sheet.save(ROOT/'tools/converter/resources/diagnostics-font.png')
    (ROOT/'assets/ui-font/diagnostics_labels.hpp').write_text('\n'.join(lines), encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('font', type=Path)
    parser.add_argument('title01', type=Path)
    args = parser.parse_args()
    prepare(args.font, args.title01)
