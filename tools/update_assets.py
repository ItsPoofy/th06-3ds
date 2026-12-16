"""Prepare the same public menu textures as the desktop converter."""
import argparse
import json
from pathlib import Path
from PIL import Image
from texture_format import write_texture

root = Path(__file__).resolve().parents[1]
resources = root / "tools/converter/resources"
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("output", type=Path)
output = parser.parse_args().output
config = json.loads((root / "updates.json").read_text())
for path in config["assets"]:
    target = output / path
    target.parent.mkdir(exist_ok=True, parents=True)
    name = target.stem
    if name in ("records-atlas", "record-headings"):
        lang = "en" if path.startswith("variants/en/") else "jp"
        name = name.removesuffix("-atlas") + "-" + lang
    with Image.open(resources / (name + ".png")) as image:
        write_texture(target, image.convert("RGBA"))
(output / "asset-version.txt").write_bytes(f"TH06-3DS assets {config['format']}\n".encode("ascii"))
