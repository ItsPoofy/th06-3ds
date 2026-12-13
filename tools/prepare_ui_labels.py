"""Build the menu atlases from the shared text catalog and style settings."""
import json
from pathlib import Path
from PIL import Image
from render_ui_label import render_label
from ui_text_styles import label_settings

ROOT = Path(__file__).resolve().parents[1]
ROLES = {'menu': 'menu', 'option': 'menu', 'content': 'menu',
         'row': 'menu_row', 'button': 'menu_row', 'help': 'help'}


def prepare(font, title01):
    catalog = json.loads((ROOT/'tools/ui_text_catalog.json').read_text(encoding='utf-8'))
    lines = ['#pragma once', 'namespace CtrUiAssets {',
             'struct Label {const char* text;int x,y,w,h;float faceTop,faceBottom;const char* style;};',
             'inline constexpr Label labels[]={']
    for filename, group in (('ui-font', False), ('content-font', True)):
        rendered = []
        for entry in catalog:
            if (entry['style'] == 'content') != group:
                continue
            tile, top, bottom = render_label(entry['text'], font, title01, **label_settings(ROLES[entry['style']]))
            rendered.append((entry, tile, top, bottom))
        shelves = []
        placed = []
        for entry, tile, top, bottom in sorted(rendered, key=lambda item: (-item[1].height, -item[1].width)):
            shelf = next((s for s in shelves if tile.height <= s[2] and s[0]+tile.width+1 <= 512), None)
            if shelf is None:
                shelf = [1, shelves[-1][1]+shelves[-1][2]+1 if shelves else 1, tile.height]
                shelves.append(shelf)
            x, y = shelf[:2]
            if y+tile.height+1 > 1024:
                raise ValueError(f'{filename} exceeds GPU dimensions')
            placed.append((x, y, tile))
            text = json.dumps(entry['text'], ensure_ascii=True)
            lines.append(f'{{{text},{x},{y},{tile.width},{tile.height},{top},{bottom},"{entry["style"]}"}},')
            shelf[0] += tile.width+1
        height = 1 << (max(y+tile.height+1 for _, y, tile in placed)-1).bit_length()
        sheet = Image.new('RGBA', (512, height))
        for x, y, tile in placed:
            sheet.paste(tile, (x, y))
        sheet.save(ROOT/f'tools/converter/resources/{filename}.png')
    lines += ['};', '}', '']
    (ROOT/'assets/ui-font/ui_labels.hpp').write_text('\n'.join(lines), encoding='utf-8')
