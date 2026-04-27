#!/usr/bin/env python3
"""Convert a 108x108 RGBA sprite sheet to a composited RGB565 C header."""

from __future__ import annotations

import argparse
from pathlib import Path
import warnings

warnings.filterwarnings("ignore", category=DeprecationWarning)
from PIL import Image


FRAME = 108
SPRITE_X = 13
SPRITE_Y = 34


def rgb_to_rgb565(r: int, g: int, b: int) -> int:
    val = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    return ((val & 0xFF) << 8) | ((val >> 8) & 0xFF)


def prefix_title(prefix: str) -> str:
    return "".join(part.capitalize() for part in prefix.split("_"))


def convert(sprite_path: Path, bg_path: Path, prefix: str, frames: int) -> str:
    sprite = Image.open(sprite_path).convert("RGBA")
    expected = (FRAME * frames, FRAME)
    if sprite.size != expected:
        raise ValueError(f"{sprite_path}: expected {expected}, got {sprite.size}")

    bg = Image.open(bg_path).convert("RGB")
    region = bg.crop((SPRITE_X, SPRITE_Y, SPRITE_X + FRAME, SPRITE_Y + FRAME)).convert("RGBA")
    pixels: list[tuple[int, int, int]] = []
    for frame in range(frames):
        base = region.copy()
        frame_img = sprite.crop((frame * FRAME, 0, (frame + 1) * FRAME, FRAME))
        base.alpha_composite(frame_img)
        pixels.extend(base.convert("RGB").getdata())

    title = prefix_title(prefix)
    lines = [
        f"// Auto-generated from {sprite_path.name} composited on bg_base. Do not edit by hand.",
        "// Frames are contiguous 108x108 blocks; swapped RGB565 for pushImage().",
        "#pragma once",
        "#include <cstdint>",
        "",
        f"static const int k{title}SpriteFrameW = {FRAME};",
        f"static const int k{title}SpriteFrameH = {FRAME};",
        f"static const int k{title}SpriteFrames = {frames};",
        "",
        f"static const uint16_t cat_{prefix}_sprite[] = {{",
    ]
    for i in range(0, len(pixels), 16):
        chunk = pixels[i : i + 16]
        vals = ", ".join(f"0x{rgb_to_rgb565(r, g, b):04X}" for r, g, b in chunk)
        lines.append(f"  {vals},")
    lines.append("};")
    lines.append("")
    return "\n".join(lines)


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("sprite", type=Path)
    parser.add_argument("bg", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("prefix")
    parser.add_argument("frames", type=int)
    args = parser.parse_args()

    args.output.write_text(convert(args.sprite, args.bg, args.prefix, args.frames), encoding="utf-8")
    print(args.output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
