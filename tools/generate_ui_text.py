"""Regenerate UI text and its settings reference through one entry point."""
import argparse
from pathlib import Path

from ui_text_styles import runtime_header, settings_notes

ROOT = Path(__file__).resolve().parents[1]
RESOURCES = ROOT/'tools/converter/resources'


def generate(font, assets):
    from prepare_ui_labels import prepare as menu_labels
    from prepare_menu_typeface import prepare as typeface
    from prepare_gameplay_status import prepare as status
    from prepare_records_ui import board_style, board_atlas
    from prepare_record_headings import prepare as headings
    from prepare_practice_return import prepare as completion
    from prepare_diagnostics_labels import prepare as diagnostics
    from prepare_hud_rank import prepare as rank
    title = assets/'data/title01.png'
    menu_labels(font, title)
    typeface(font, title)
    status(font, title)
    geometry, colors = board_style(assets, font)
    board_atlas(RESOURCES, font, geometry, colors, title)
    headings(font, title)
    completion(font, title)
    diagnostics(font, title)
    rank(font)
    (ROOT/'assets/ui-font/text_styles.hpp').write_text(runtime_header(), encoding='utf-8')
    (ROOT/'tools/UI_TEXT.md').write_text(settings_notes(), encoding='utf-8')


if __name__ == '__main__':
    parser = argparse.ArgumentParser()
    parser.add_argument('--font', required=True, type=Path)
    parser.add_argument('--assets', required=True, type=Path)
    args = parser.parse_args()
    generate(args.font, args.assets)
