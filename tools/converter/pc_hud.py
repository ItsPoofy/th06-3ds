"""Translate the retexture pack's PC HUD without replacing its frame art."""
from PIL import Image

from texture_format import decode_texture, write_texture


def prepare(assets, resources):
    source = assets / 'variants/retexture/textures'
    output = assets / 'variants/retexture-pc-en/textures'
    for stem in ('front', 'ascii', 'asciis'):
        name = stem + '.anm.bin'
        texture = source / name
        overlay = resources / (name + '.overlay.png')
        mask = resources / (name + '.mask.png')
        if not texture.is_file() or not overlay.is_file() or not mask.is_file():
            continue
        image = decode_texture(texture)
        with Image.open(overlay) as labels, Image.open(mask) as coverage:
            image.paste(labels.convert('RGBA'), (0, 0), coverage)
        output.mkdir(parents=True, exist_ok=True)
        write_texture(output / name, image)
