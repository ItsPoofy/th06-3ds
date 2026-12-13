"""Render the modern spell HUD in the port's fonts, without reference-game art."""
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont
from prepare_assets import write_texture
from ui_text_styles import STYLES
from spell_title_art import prepare as prepare_spell_title_art


# TH20's Bonus and History face (ascii_1280.png), one row per pixel from the
# top of the capitals to the bottom of the descenders: white shading to blue.
LABEL_FACE = [(255, 255, 255), (245, 251, 255), (232, 246, 255), (216, 240, 255), (199, 233, 255),
              (179, 226, 255), (159, 218, 255), (138, 210, 255), (117, 201, 255), (96, 193, 255),
              (76, 185, 255), (56, 178, 255), (39, 171, 255), (23, 165, 255), (10, 160, 255)]


def atlas(font_path):
    image = Image.new('RGBA', (512, 512))
    draw = ImageDraw.Draw(image)

    def text(value, rect, size, centered=True, stroke=1, face=None):
        x, y, width, height = rect
        oversample = 3
        font = ImageFont.truetype(str(font_path), size*oversample)
        box = font.getbbox(value)
        border = stroke*oversample
        if box[2]-box[0]+2*border > width*oversample or box[3]-box[1]+2*border > height*oversample:
            raise ValueError(f'Boss HUD glyph does not fit: {value}')
        left = (width*oversample-box[2]+box[0])/2-box[0] if centered else border-box[0]
        top = border-box[1]
        tile = Image.new('RGBA', (width*oversample, height*oversample))
        ImageDraw.Draw(tile).text((left, top), value, font=font, fill='white',
                                 stroke_width=border, stroke_fill='black')
        if face:
            mask = Image.new('L', tile.size)
            ImageDraw.Draw(mask).text((left, top), value, font=font, fill=255)
            first, last = top+font.getbbox('H')[1], top+font.getbbox('y')[3]-1
            colors = Image.new('RGBA', tile.size)
            for row in range(tile.height):
                position = min(max((row-first)/max(1, last-first), 0), 1)*(len(face)-1)
                index = int(position)
                color = tuple(round(face[index][channel]+(face[min(index+1, len(face)-1)][channel]-face[index][channel])*(position-index)) for channel in range(3))
                colors.paste((*color, 255), (0, row, tile.width, row+1))
            colors.putalpha(mask)
            tile.alpha_composite(colors)
        image.paste(tile.resize((width, height), Image.Resampling.LANCZOS), (x, y))

    for i, value in enumerate('0123456789'):
        text(value, (i*32, 0, 32, 52), 40, stroke=2)
    for i, value in enumerate('0123456789./'):
        # Proportional glyphs share a left bearing, including the narrow slash.
        text(value, (i*22, 56, 11, 17), STYLES['boss_information'].size, False)
    for value, rect, face in [('Bonus', (0, 96, 48, 16), LABEL_FACE), ('History', (112, 96, 64, 16), LABEL_FACE),
                              ('Failed', (256, 96, 48, 16), None)]:
        text(value, rect, STYLES['boss_information'].size, False, face=face)
    # Names stay in the same Latin form on both language HUDs, as in modern Touhou.
    names = ['Reimu Hakurei', 'Marisa Kirisame', 'Rumia', 'Daiyousei', 'Cirno',
             'Hong Meiling', 'Koakuma', 'Patchouli Knowledge', 'Sakuya Izayoi',
             'Remilia Scarlet', 'Flandre Scarlet']
    for i, value in enumerate(names):
        text(value, ((i%2)*256, 128+(i//2)*32, 128, 16), STYLES['boss_name'].size, False)
        text(value, ((i%2)*256, 384+(i//2)*20, 256, 20), STYLES['classic_boss_name'].size, False)
    # Separate outline coverage lets entering counters keep a black border while their faces fade in.
    for index in range(12):
        glyph = image.crop((index*22, 56, index*22+11, 73))
        red, green, blue, alpha = glyph.split()
        face = ImageChops.lighter(ImageChops.lighter(red, green), blue)
        outline = Image.new('RGBA', (13, 19))
        coverage = Image.new('L', outline.size)
        coverage.paste(ImageChops.multiply(alpha, ImageChops.invert(face)), (1, 1))
        outline.putalpha(coverage.filter(ImageFilter.MaxFilter(3)))
        image.paste(outline, (index*26, 336))
    return image


def prepare(assets, resources):
    # Match the DFPOP HUD/shot-type labels; English MS Gothic text uses the
    # separate Biolinum runtime path.
    write_texture(assets/'textures'/'boss-spell-hud.bin', atlas(resources/'dfpop1std-w5.otf'))
    prepare_spell_title_art(assets,resources)
