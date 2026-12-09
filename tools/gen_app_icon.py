#!/usr/bin/env python3
"""Generate the application PNG and multi-size ICO from pics/logo.svg.

Development only; not needed to build or run CapGo.
Dependencies: python -m pip install resvg-py==0.5.0 Pillow
Usage: python tools/gen_app_icon.py
"""

from io import BytesIO
from pathlib import Path

from PIL import Image
from resvg_py import svg_to_bytes


ROOT = Path(__file__).resolve().parent.parent
ICON_SIZES = (16, 20, 24, 32, 40, 48, 64, 128, 256)


def main():
    svg = (ROOT / "pics/logo.svg").read_text(encoding="utf-8")
    frames = []
    for size in ICON_SIZES:
        # Supersampling keeps the vector edges smooth at small Windows DPI sizes.
        png = svg_to_bytes(
            svg_string=svg,
            width=size * 4,
            height=size * 4,
            skip_system_fonts=True,
        )
        with Image.open(BytesIO(png)) as image:
            frame = image.convert("RGBA").resize((size, size), Image.Resampling.LANCZOS)
        frames.append(frame)

    frames[-1].save(ROOT / "pics/icon.png")
    frames[-1].save(
        ROOT / "res/CapGo.ico",
        format="ICO",
        sizes=[(size, size) for size in ICON_SIZES],
        append_images=frames[:-1],
    )
    print("Generated pics/icon.png and res/CapGo.ico from pics/logo.svg")


if __name__ == "__main__":
    main()
