#!/usr/bin/env python3
"""Convert a PNG image to a C array of RGB565 pixels for M5Unified."""

import sys
import warnings
from pathlib import Path

warnings.filterwarnings("ignore", category=DeprecationWarning)
from PIL import Image


def rgb_to_rgb565(r: int, g: int, b: int, swap: bool = True) -> int:
    val = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    if swap:
        val = ((val & 0xFF) << 8) | ((val >> 8) & 0xFF)
    return val


def convert(png_path: Path, array_name: str) -> str:
    img = Image.open(png_path).convert("RGB")
    w, h = img.size
    pixels = list(img.getdata())  # noqa: deprecated-getdata

    lines = [
        f"// Auto-generated from {png_path.name} ({w}x{h})",
        f"#pragma once",
        f"#include <cstdint>",
        f"",
        f"static const uint16_t {array_name}[] = {{",
    ]

    for i in range(0, len(pixels), 16):
        chunk = pixels[i : i + 16]
        vals = ", ".join(f"0x{rgb_to_rgb565(r, g, b):04X}" for r, g, b in chunk)
        lines.append(f"  {vals},")

    lines.append("};")
    lines.append(f"// {w} * {h} = {w * h} pixels")
    return "\n".join(lines) + "\n"


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <input.png> [array_name]")
        sys.exit(1)

    png = Path(sys.argv[1])
    name = sys.argv[2] if len(sys.argv) > 2 else "bg_image"
    out = convert(png, name)
    print(out)
