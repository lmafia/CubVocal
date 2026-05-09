#!/usr/bin/env python3
"""Convert cat sprite sheets to RGB565 C arrays with a transparent color key."""

from __future__ import annotations

from pathlib import Path
import sys
import warnings

warnings.filterwarnings("ignore", category=DeprecationWarning)
from PIL import Image


FRAME = 108
COLOR_KEY_RGB = (255, 0, 255)
COLOR_KEY_RGB565_SWAPPED = 0x1FF8
STATES = [
    ("ready", 6),
    ("listen", 8),
    ("yes", 4),
    ("no", 4),
    ("error", 6),
]


def rgb_to_rgb565(r: int, g: int, b: int) -> int:
    val = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    return ((val & 0xFF) << 8) | ((val >> 8) & 0xFF)


def convert_sheet(path: Path, array_name: str, frames: int) -> tuple[str, int]:
    img = Image.open(path).convert("RGBA")
    expected = (FRAME * frames, FRAME)
    if img.size != expected:
        raise ValueError(f"{path}: expected {expected}, got {img.size}")

    pixels = []
    transparent = 0
    for r, g, b, a in img.getdata():
        if a < 128:
            pixels.append(COLOR_KEY_RGB565_SWAPPED)
            transparent += 1
        else:
            pixels.append(rgb_to_rgb565(r, g, b))

    lines = [f"static const uint16_t {array_name}[] = {{"]
    for i in range(0, len(pixels), 16):
        vals = ", ".join(f"0x{v:04X}" for v in pixels[i : i + 16])
        lines.append(f"  {vals},")
    lines.append("};")
    lines.append("")
    return "\n".join(lines), transparent


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        print(f"Usage: {argv[0]} <sheet-dir> <output-header>", file=sys.stderr)
        return 2

    sheet_dir = Path(argv[1])
    output = Path(argv[2])
    parts = [
        "// Auto-generated cat sprite sheets. Do not edit by hand.",
        "#pragma once",
        "#include <cstdint>",
        "",
        f"static const int kCatFrameW = {FRAME};",
        f"static const int kCatFrameH = {FRAME};",
        f"static const uint16_t kCatTransparent = 0x{COLOR_KEY_RGB565_SWAPPED:04X};",
        "",
    ]

    for state, frames in STATES:
        array_name = f"cat_{state}_sheet"
        sheet_path = sheet_dir / f"cat_{state}_sheet.png"
        body, transparent = convert_sheet(sheet_path, array_name, frames)
        if transparent == 0:
            raise ValueError(f"{sheet_path}: expected transparent pixels")
        parts.append(f"// {state.upper()} {frames} frames")
        parts.append(body)

    parts.append("struct CatSheet {")
    parts.append("  const uint16_t* pixels;")
    parts.append("  uint8_t frames;")
    parts.append("};")
    parts.append("")
    parts.append("static const CatSheet kCatReady = { cat_ready_sheet, 6 };")
    parts.append("static const CatSheet kCatListen = { cat_listen_sheet, 8 };")
    parts.append("static const CatSheet kCatYes = { cat_yes_sheet, 4 };")
    parts.append("static const CatSheet kCatNo = { cat_no_sheet, 4 };")
    parts.append("static const CatSheet kCatError = { cat_error_sheet, 6 };")
    parts.append("")

    output.write_text("\n".join(parts), encoding="utf-8")
    print(output)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))

