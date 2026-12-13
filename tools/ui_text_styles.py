"""Text roles shared by asset builders and generated runtime constants."""
from dataclasses import dataclass


@dataclass(frozen=True)
class TextStyle:
    font: str
    size: int
    stroke: int
    padding: int
    samples: int
    fitting: str
    notes: str


STYLES = {
    'menu': TextStyle('pop', 22, 2, 2, 3, 'natural', 'Main menu and options'),
    'menu_row': TextStyle('pop', 16, 1, 2, 3, 'natural', 'Compact menu rows'),
    'help': TextStyle('pop', 12, 1, 2, 3, 'natural', 'Control binding hints'),
    'practice': TextStyle('pop', 18, 2, 2, 3, 'width only', 'Practice Stage, target, history and names; keep height and compress long names horizontally'),
    'replay_body': TextStyle('pop', 12, 1, 2, 3, 'ellipsis', 'Replay table and Music Room controls'),
    'replay_detail': TextStyle('pop', 15, 1, 2, 3, 'ellipsis', 'Replay details'),
    'practice_mode': TextStyle('pop', 23, 1, 2, 3, 'natural', 'Mode cards; visible letters centered in the card'),
    'practice_title': TextStyle('pop', 32, 1, 2, 3, 'natural', 'Practice top-screen title'),
    'difficulty_card': TextStyle('pop', 26, 1, 0, 3, 'natural', 'Custom practice difficulty; face center at card y + 19'),
    'stage_status': TextStyle('pop', 13, 1, 0, 3, 'natural', 'Stage and difficulty sidebar indicators'),
    'records_option': TextStyle('pop', 15, 1, 0, 3, 'natural', 'Score top-screen filters and bottom-screen choices share this size'),
    'caption': TextStyle('pop', 11, 1, 0, 3, 'natural', 'Visible letter center aligns with the horizontal rule'),
    'records_title': TextStyle('pop', 19, 1, 0, 3, 'natural', 'Dreamy Records and Replays'),
    'records_subtitle': TextStyle('pop', 8, 1, 0, 3, 'natural', 'Title subtitle'),
    'confirmation': TextStyle('pop', 22, 2, 2, 3, 'two lines', 'Replay confirmation and Yes/No'),
    'hud_rank': TextStyle('pop', 14, 1, 0, 1, 'natural', 'Native hinting; match Point gradient; no resampling or soft shadow'),
    'boss_name': TextStyle('dfpop', 12, 1, 0, 3, 'natural', 'Modern boss name at logical playfield resolution'),
    'classic_boss_name': TextStyle('dfpop', 16, 1, 0, 3, 'natural', 'Classic boss name at logical playfield resolution'),
    'boss_information': TextStyle('dfpop', 12, 1, 0, 3, 'natural', 'Bonus, History and counters'),
    'practice_countdown': TextStyle('pop', 16, 1, 2, 3, 'fit during generation', 'Completion overlay, maximum width 190'),
    'practice_action': TextStyle('pop', 22, 2, 2, 3, 'fit during generation', 'Completion actions, maximum width 280'),
}

FONT_FILES = {'pop': 'popw12.ttf', 'dfpop': 'dfpop1std-w5.otf'}


def label_settings(role):
    style = STYLES[role]
    return {'font_size': style.size, 'stroke_width': style.stroke, 'padding': style.padding}


def runtime_header():
    names = {
        'Practice': 'practice', 'ReplayBody': 'replay_body', 'ReplayDetail': 'replay_detail',
        'PracticeMode': 'practice_mode', 'PracticeTitle': 'practice_title',
        'RecordsOption': 'records_option', 'Caption': 'caption',
    }
    lines = ['#pragma once', 'namespace CtrUiTextStyles {']
    lines += [f'inline constexpr int {name} = {STYLES[role].size};' for name, role in names.items()]
    return '\n'.join(lines + ['}', ''])


def settings_notes():
    lines = ['# UI text settings', '',
        'Regenerate with `python tools/generate_ui_text.py --font <popw12.ttf> --assets <converted-assets>`.', '',
        'Sizes are final screen pixels unless the role says logical playfield resolution. '
        'Fixed labels draw at 1:1 on whole pixel origins. Practice names and gameplay spell titles keep their '
        'font height and may compress horizontally. Animated sprites keep the original animation transforms.', '',
        '| Role | Font | Size | Outline | Padding | Render samples | Fitting | Placement |',
        '| --- | --- | ---: | ---: | ---: | ---: | --- | --- |']
    for name, style in STYLES.items():
        lines.append(f'| {name} | {FONT_FILES[style.font]} | {style.size} | {style.stroke} | '
                     f'{style.padding} | {style.samples}× | {style.fitting} | {style.notes} |')
    lines += ['', 'Gameplay spell titles use Biolinum in English and the existing Japanese game font. '
        'The TextHelper font role, outline, and width-only fitting remain in effect.', '',
        'Difficulty-selection scoreboards use the original ASCII glyphs and 14-pixel logical advance. '
        'Shot selection uses select04 sprites and their original spacing. Music Room descriptions use '
        'the same 1.4 logical scale as song titles, with word wrapping.', '',
        'Static menu labels are listed in `tools/ui_text_catalog.json`. The generator packs their atlases '
        'and writes the C++ label coordinates. Runtime text sizes come from the same role settings.', '',
        'Menu text uses Pillow BASIC layout at three times the target size, followed by one Lanczos reduction. '
        'The soft shadow is offset by size/13, blurred by size/26, and uses 65% opacity. '
        'Rank uses native hinting and a one-pixel outline.', '',
        'Gradient colors come from the original title and difficulty sheets. Rank samples Point. '
        'Record captions use white faces with selection tint applied at draw time.', '']
    return '\n'.join(lines)
