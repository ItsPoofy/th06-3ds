"""Prepare original and Steam Classic assets and tiled PICA textures."""
from pathlib import Path
import io
import struct
import numpy as np
from PIL import Image
from stage_surfaces import prepare as prepare_surface
from steam_classic_assets import normalize

from game_archives import archives, unpack
from texture_format import write_texture, ANM_FORMATS



def prepare(source, root=None, resources=None):
    root = root or source
    root.mkdir(parents=True, exist_ok=True)
    assets = {}
    for archive in archives(source):
        assets.update(unpack(archive))
    if not assets:
        raise ValueError('No TH06 game archives were found. Select the original or Steam Classic game folder containing the DAT archives and bgm folder; save and configuration DAT files are ignored.')
    assets = normalize(assets, resources or Path(__file__).parent/'converter/resources')
    raw, textures = root / 'data', root / 'textures'
    raw.mkdir(exist_ok=True)
    textures.mkdir(exist_ok=True)
    images = {}
    for name, data in assets.items():
        (raw / name).parent.mkdir(parents=True, exist_ok=True)
        (raw / name).write_bytes(prepare_surface(name, data))
        if name.lower().endswith(('.bmp', '.png', '.jpg', '.dds')):
            images[name] = Image.open(io.BytesIO(data)).convert('RGBA')
            (textures / name).parent.mkdir(parents=True, exist_ok=True)
            write_texture(textures / (name + '.bin'), images[name])
    count = 0
    for name, data in assets.items():
        if not name.endswith('.anm'):
            continue
        fields = struct.unpack_from('<16I', data)
        w, h, fmt, name_offset, alpha_offset = fields[3], fields[4], fields[5], fields[7], fields[9]
        image_name = data[name_offset:].split(b'\0', 1)[0].decode('ascii')
        if image_name.startswith('@'):
            print(name, 'dynamic', w, h)
            continue
        image_name = image_name.replace('\\', '/').rsplit('/', 1)[-1]
        image = images[image_name].resize((w, h), Image.Resampling.LANCZOS)
        # Preserve the original texture format's quantization and opacity.
        a = np.array(image)
        if fmt in (3, 4):
            a[:, :, 3] = 255
        if fmt in (2, 3):
            for channel, levels in enumerate((31, 63 if fmt == 3 else 31, 31)):
                a[:, :, channel] = ((a[:, :, channel].astype(np.uint16) >> (2 if levels == 63 else 3)) * 255 // levels)
            if fmt == 2:
                a[:, :, 3] = (a[:, :, 3] >= 128) * 255
        if fmt == 5:
            a = (a >> 4) * 17
        if alpha_offset:
            alpha_name = data[alpha_offset:].split(b'\0', 1)[0].decode('ascii')
            alpha_name = alpha_name.replace('\\', '/').rsplit('/', 1)[-1]
            alpha = np.asarray(images[alpha_name].resize((w, h), Image.Resampling.LANCZOS))[:, :, 0]
            if fmt == 2:
                alpha = (alpha >= 128) * 255
            elif fmt == 5:
                alpha = (alpha >> 4) * 17
            a[:, :, 3] = alpha
        write_texture(textures / (name + '.bin'), Image.fromarray(a), ANM_FORMATS[fmt])
        count += 1
    print(f'Prepared {len(assets)} files, {len(images)} surfaces, {count} animation textures')
    for name, data in assets.items():
        if name.endswith('.std'):
            paths = [data[656 + i * 128:784 + i * 128].split(b'\0', 1)[0] for i in range(4)]
            print(name, paths)


if __name__ == '__main__':
    import sys
    prepare(Path(sys.argv[1]))
