#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Makes PC5 Private's tile icon and its Home-screen pictures from the ones beside this script.

    art/make-art.py [OUT_DIR] [--background-4k FILE.ppm] [--launch-4k FILE.ppm]   (default: art/)

icon0.png  512x512    from icon-source.png: an army helmet in a dark room, lit from behind, with
                      the one chevron of a Private painted on it
pic0.png   1920x1080  from background-source.png: the helmet on the right, clear of the app's
                      name and Play, which Home shows on the left

--background-4k and --launch-4k write the background, and launch-source.png (the helmet near the
middle), at 3840x2160 as PPMs besides. tools/make-dds.c makes the home screen's
sce_sys/pic0.dds and pic1.dds from them (the shell shows a DDS, BC7 at 4K: pic0 while PC5's tile
is chosen, pic1 while it starts).

Each picture is scaled to cover its size and cut to the middle. The output depends only on the
pictures, this script and Pillow.
"""
import sys
from pathlib import Path

from PIL import Image

HERE = Path(__file__).resolve().parent


def cover(source: Path, width: int, height: int) -> Image.Image:
    """The picture scaled to cover width x height, cut to the middle."""
    with Image.open(source) as picture:
        picture = picture.convert("RGB")
        scale = max(width / picture.width, height / picture.height)
        size = (max(width, round(picture.width * scale)), max(height, round(picture.height * scale)))
        picture = picture.resize(size, Image.LANCZOS)
        left, top = (size[0] - width) // 2, (size[1] - height) // 2
        return picture.crop((left, top, left + width, top + height))


def main() -> int:
    args = sys.argv[1:]
    four_k = {}   # a picture beside this script -> its file at 4K
    for option, source in (("--background-4k", "background-source.png"), ("--launch-4k", "launch-source.png")):
        if option in args:
            at = args.index(option)
            four_k[source] = Path(args[at + 1])
            del args[at:at + 2]
    out = Path(args[0]) if args else HERE
    out.mkdir(parents=True, exist_ok=True)
    cover(HERE / "icon-source.png", 512, 512).save(out / "icon0.png", optimize=True)
    cover(HERE / "background-source.png", 1920, 1080).save(out / "pic0.png", optimize=True)
    print(f"make-art: {out / 'icon0.png'} and {out / 'pic0.png'}")
    for source, made in four_k.items():
        cover(HERE / source, 3840, 2160).save(made, format="PPM")
        print(f"make-art: {made}")
    return 0


if __name__ == "__main__":
    sys.exit(main())
