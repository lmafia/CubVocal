#!/usr/bin/env python3
"""Split a vertical sprite sheet into individual state strips and generate C header."""

import sys
import warnings
from pathlib import Path

warnings.filterwarnings("ignore", category=DeprecationWarning)
from PIL import Image

STATES = [
    "Ready", "Conn", "Listen", "Send",
    "Yes", "No", "Done", "Wait",
    "Update", "Sleep", "Error",
]

STRIP_H = 62
# Crop borders: left=2, right=2, top=4, bottom=4
CROP = (2, 4, 133, 58)  # (left, top, right, bottom) → 131×54


def rgb_to_rgb565(r: int, g: int, b: int) -> int:
    val = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3)
    # Byte-swap for ESP32 LE -> ST7789 BE
    return ((val & 0xFF) << 8) | ((val >> 8) & 0xFF)


def convert_sheet(png_path: Path) -> str:
    img = Image.open(png_path).convert("RGB")
    w, h = img.size
    assert w == 135, f"expected width 135, got {w}"
    assert h == STRIP_H * len(STATES), f"expected height {STRIP_H * len(STATES)}, got {h}"

    cw = CROP[2] - CROP[0]  # 131
    ch = CROP[3] - CROP[1]  # 54
    # Position on screen: bottom area starts at y=178, offset by crop top
    screen_x = CROP[0]
    screen_y = 178 + CROP[1]

    lines = [
        f"// Auto-generated from {png_path.name} ({w}x{h}), cropped to {cw}x{ch}",
        f"#pragma once",
        f"#include <cstdint>",
        f"",
        f"static const int kBottomW = {cw};",
        f"static const int kBottomH = {ch};",
        f"static const int kBottomX = {screen_x};",
        f"static const int kBottomY = {screen_y};",
        f"static const int kBottomStates = {len(STATES)};",
        f"",
    ]

    for i, name in enumerate(STATES):
        y0 = i * STRIP_H
        strip = img.crop((0, y0, w, y0 + STRIP_H)).crop(CROP)
        pixels = list(strip.getdata())
        array_name = f"bottom_{name.lower()}"
        lines.append(f"// [{i}] {name} ({cw}x{ch})")
        lines.append(f"static const uint16_t {array_name}[] = {{")
        for j in range(0, len(pixels), 16):
            chunk = pixels[j : j + 16]
            vals = ", ".join(f"0x{rgb_to_rgb565(r, g, b):04X}" for r, g, b in chunk)
            lines.append(f"  {vals},")
        lines.append("};")
        lines.append("")

    # Index array for easy lookup
    lines.append(f"static const uint16_t* bottom_sheets[{len(STATES)}] = {{")
    for name in STATES:
        lines.append(f"  bottom_{name.lower()},")
    lines.append("};")
    lines.append("")

    return "\n".join(lines)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <bottom_sheet.png>")
        sys.exit(1)
    out = convert_sheet(Path(sys.argv[1]))
    print(out)
