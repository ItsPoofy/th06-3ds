"""Shared supersampled text rasterizer; generate assets with generate_ui_text.py."""
from collections import Counter
from functools import lru_cache
from pathlib import Path
import numpy as np
from PIL import Image, ImageDraw, ImageFilter, ImageFont
from ui_text_styles import label_settings

ROOT = Path(__file__).resolve().parent.parent
SHEET = ROOT/'tools/converter/resources/ui-font.png'
HEADER = ROOT/'assets/ui-font/ui_labels.hpp'
STYLES = {
    'menu': label_settings('menu'), 'option': label_settings('menu'),
    'row': label_settings('menu_row'), 'button': label_settings('menu_row'),
}


@lru_cache(maxsize=None)
def neutral_profile(title01):
    image = Image.open(title01).convert('RGB')
    values = []
    # Start's face occupies rows 5..22. Ignore its antialiased edge and shadow.
    for y in range(5, 23):
        colors = Counter(image.getpixel((x, y))[0] for x in range(72)
                         if len(set(image.getpixel((x, y)))) == 1 and image.getpixel((x, y))[0] >= 130)
        values.append(colors.most_common(1)[0][0])
    return [(255, 255, 255)] + [(255, 255, 255) if v >= 254 else (v, v, v) for v in values[1:]]


def apply_face_gradient(image, mask, profile, rows=None):
    """Color the face layer with the profile from its top row to its bottom row.

    rows gives other top and bottom rows, so separately drawn glyphs share one
    line's shading; rows outside them take the profile's end colors."""
    bounds = mask.getbbox()
    if not bounds:
        return image
    top, bottom = rows or (bounds[1], bounds[3] - 1)
    pixels = image.load()
    for y in range(bounds[1], bounds[3]):
        position = min(max((y-top)*(len(profile)-1)/max(1, bottom-top), 0), len(profile)-1)
        index = int(position)
        fraction = position-index
        color = tuple(round(profile[index][c]*(1-fraction)+profile[min(index+1, len(profile)-1)][c]*fraction)
                      for c in range(3))
        for x in range(bounds[0], bounds[2]):
            if mask.getpixel((x, y)):
                pixels[x, y] = color + (pixels[x, y][3],)
    return image


def mask_for(text, font, stroke):
    box = font.getbbox(text, stroke_width=stroke)
    width, height = max(1, box[2]-box[0]), max(1, box[3]-box[1])
    outer = Image.new('L', (width, height))
    inner = Image.new('L', (width, height))
    ImageDraw.Draw(outer).text((-box[0], -box[1]), text, font=font, fill=255, stroke_width=stroke, stroke_fill=255)
    ImageDraw.Draw(inner).text((-box[0], -box[1]), text, font=font, fill=255)
    return outer, inner


def render_label(text, font_path, title01, font_size, stroke_width, padding, profile=None, face_rows=None, layers=False):
    """The label image and its face's top and bottom rows. face_rows gives the
    shading's top and bottom in the font's own coordinates at native size.
    With layers, returns the shadow-and-stroke image and the face image instead."""
    font = ImageFont.truetype(str(font_path), font_size, layout_engine=ImageFont.Layout.BASIC)
    scale = 3
    native_box = font.getbbox(text, stroke_width=stroke_width)
    native_size = (max(1, native_box[2]-native_box[0]), max(1, native_box[3]-native_box[1]))
    face_bounds = mask_for(text, font, stroke_width)[1].getbbox()
    large = ImageFont.truetype(str(font_path), font_size*scale, layout_engine=ImageFont.Layout.BASIC)
    outer, inner = mask_for(text, large, stroke_width*scale)
    base = Image.new('RGBA', outer.size, (0, 0, 0, 0))
    base.putalpha(outer)
    gradient = Image.new('RGBA', inner.size)
    gradient.paste((255, 255, 255, 255), (0, 0, *gradient.size))
    gradient.putalpha(inner)
    rows = None
    if face_rows:
        large_box = large.getbbox(text, stroke_width=stroke_width*scale)
        rows = (face_rows[0]*scale-large_box[1], face_rows[1]*scale-large_box[1])
    gradient = apply_face_gradient(gradient, inner, profile or neutral_profile(str(title01)), rows)
    base = Image.alpha_composite(base, gradient)
    base = base.resize(native_size, Image.Resampling.LANCZOS)
    outer = outer.resize(native_size, Image.Resampling.LANCZOS)
    shadow_offset = max(1, round(font_size/13))
    shadow_blur = max(.5, font_size/26)
    margin = padding+3
    size = (base.width+margin*2+shadow_offset, base.height+margin*2+shadow_offset)
    mask = Image.new('L', size)
    mask.paste(outer, (margin+shadow_offset, margin+shadow_offset))
    mask = mask.filter(ImageFilter.GaussianBlur(shadow_blur)).point(lambda a: round(a*.65))
    image = Image.new('RGBA', size, (0, 0, 0, 0))
    image.putalpha(mask)
    if layers:
        # The shadow and black stroke, then the face alone, so a line drawn one
        # glyph at a time can put every stroke beneath every face as a label does.
        stroke = Image.new('RGBA', native_size, (0, 0, 0, 0))
        stroke.putalpha(outer)
        image.alpha_composite(stroke, (margin, margin))
        face = Image.new('RGBA', size, (0, 0, 0, 0))
        face.alpha_composite(gradient.resize(native_size, Image.Resampling.LANCZOS), (margin, margin))
        return image, face
    image.alpha_composite(base, (margin, margin))
    return image, margin+face_bounds[1], margin+face_bounds[3]-1
