"""Native PICA texture storage shared by game and UI conversion."""
from enum import IntEnum
import struct

import numpy as np
from PIL import Image


class Format(IntEnum):
    RGBA8 = 0
    RGB8 = 1
    RGBA5551 = 2
    RGB565 = 3
    RGBA4 = 4


HEADER = struct.Struct('<4s6I')
MAGIC = b'TXN2'
ANM_FORMATS = {0: Format.RGBA8, 1: Format.RGBA8, 2: Format.RGBA5551,
               3: Format.RGB565, 4: Format.RGB8, 5: Format.RGBA4}


def bytes_per_pixel(fmt):
    return 4 if fmt == Format.RGBA8 else 3 if fmt == Format.RGB8 else 2


def native_format(image, anm_format):
    candidate = ANM_FORMATS[anm_format]
    pixels = np.asarray(image.convert('RGBA'))
    quantized = pixels.copy()
    if candidate == Format.RGBA4:
        quantized = (pixels >> 4)*17
    elif candidate in (Format.RGBA5551, Format.RGB565):
        for channel, levels in enumerate((31, 63 if candidate == Format.RGB565 else 31, 31)):
            shift = 2 if levels == 63 else 3
            quantized[:, :, channel] = (pixels[:, :, channel].astype(np.uint16) >> shift)*255//levels
        quantized[:, :, 3] = (pixels[:, :, 3] >= 128)*255 if candidate == Format.RGBA5551 else 255
    elif candidate == Format.RGB8:
        quantized[:, :, 3] = 255
    return candidate if np.array_equal(pixels, quantized) else Format.RGBA8


def tile(pixels):
    height, width, channels = pixels.shape
    indices = [sum(((x >> b) & 1) << (2*b) | ((y >> b) & 1) << (2*b+1)
                   for b in range(3)) for y in range(8) for x in range(8)]
    inverse = np.argsort(indices)
    blocks = pixels.reshape(height//8, 8, width//8, 8, channels).transpose(0, 2, 1, 3, 4)
    return blocks.reshape(-1, 64, channels)[:, inverse].tobytes()


def encode_pixels(image, fmt):
    rgba = np.asarray(image.convert('RGBA'), dtype=np.uint16)
    red, green, blue, alpha = rgba.transpose(2, 0, 1)
    if fmt == Format.RGBA8:
        return rgba[:, :, ::-1].astype(np.uint8)
    if fmt == Format.RGB8:
        return rgba[:, :, 2::-1].astype(np.uint8)
    if fmt == Format.RGBA5551:
        packed = (red >> 3) << 11 | (green >> 3) << 6 | (blue >> 3) << 1 | (alpha >= 128)
    elif fmt == Format.RGB565:
        packed = (red >> 3) << 11 | (green >> 2) << 5 | (blue >> 3)
    else:
        packed = (red >> 4) << 12 | (green >> 4) << 8 | (blue >> 4) << 4 | (alpha >> 4)
    return packed.astype('<u2').view(np.uint8).reshape(*packed.shape, 2)


def write_texture(path, image, fmt=Format.RGBA8):
    fmt = Format(fmt)
    width, height = image.size
    if not 0 < width <= 1024 or not 0 < height <= 1024:
        raise ValueError(f'Unsupported texture dimensions: {image.size}')
    padded_width = max(8, 1 << (width-1).bit_length())
    padded_height = max(8, 1 << (height-1).bit_length())
    canvas = Image.new('RGBA', (padded_width, padded_height))
    canvas.paste(image.convert('RGBA'), (0, 0))
    path.write_bytes(HEADER.pack(MAGIC, width, height, padded_width, padded_height, fmt, 0)
                     + tile(encode_pixels(canvas, fmt)))


def decode_texture(path):
    raw = path.read_bytes()
    magic, width, height, padded_width, padded_height, fmt, max_level = HEADER.unpack_from(raw)
    if magic != MAGIC or fmt not in Format._value2member_map_:
        raise ValueError(f'Unsupported prepared texture: {path}')
    channels = bytes_per_pixel(fmt)
    tiled = np.frombuffer(raw, dtype=np.uint8, offset=HEADER.size,
                         count=padded_width*padded_height*channels).reshape(padded_height//8, padded_width//8, 64, channels)
    indices = [sum(((x >> b) & 1) << (2*b) | ((y >> b) & 1) << (2*b+1)
                   for b in range(3)) for y in range(8) for x in range(8)]
    pixels = tiled[:, :, indices].reshape(padded_height//8, padded_width//8, 8, 8, channels)
    pixels = pixels.transpose(0, 2, 1, 3, 4).reshape(padded_height, padded_width, channels)[:height, :width]
    if fmt == Format.RGBA8:
        return Image.fromarray(pixels[:, :, ::-1])
    if fmt == Format.RGB8:
        return Image.fromarray(pixels[:, :, ::-1], 'RGB').convert('RGBA')
    packed = pixels.copy().view('<u2').reshape(height, width).astype(np.uint32)
    if fmt == Format.RGBA5551:
        rgba = [(packed >> 11)*255//31, ((packed >> 6)&31)*255//31,
                ((packed >> 1)&31)*255//31, (packed&1)*255]
    elif fmt == Format.RGB565:
        rgba = [(packed >> 11)*255//31, ((packed >> 5)&63)*255//63,
                (packed&31)*255//31, np.full_like(packed, 255)]
    else:
        rgba = [(packed >> shift & 15)*17 for shift in (12, 8, 4, 0)]
    return Image.fromarray(np.stack(rgba, axis=2).astype(np.uint8))
