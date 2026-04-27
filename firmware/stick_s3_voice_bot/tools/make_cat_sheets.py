#!/usr/bin/env python3
"""Generate first-pass pixel cat sprite sheets from the base 108x108 cat asset."""

from __future__ import annotations

from pathlib import Path
import sys
import warnings

warnings.filterwarnings("ignore", category=DeprecationWarning)
from PIL import Image, ImageDraw


FRAME = 108
STATE_FRAMES = {
    "ready": 10,
    "listen": 8,
    "yes": 4,
    "no": 4,
    "error": 6,
}


def paste_scaled(canvas: Image.Image, cat: Image.Image, w: int, h: int, x: int, y: int) -> None:
    resized = cat.resize((w, h), Image.Resampling.NEAREST)
    canvas.alpha_composite(resized, (x, y))


def make_frame(base: Image.Image, state: str, frame: int) -> Image.Image:
    canvas = Image.new("RGBA", (FRAME, FRAME), (255, 255, 255, 0))
    cat = base.copy()
    draw = ImageDraw.Draw(cat)

    if state == "ready":
        phase = frame % 10
        breath_h = [104, 105, 106, 107, 108, 107, 106, 105, 104, 105][phase]
        breath_w = [107, 107, 108, 108, 108, 108, 108, 107, 107, 107][phase]
        x = (FRAME - breath_w) // 2
        y = FRAME - breath_h

        # Soft eye motion, with one slow blink. The body movement comes from the bottom-anchored resize.
        eye_bg_left = (34, 36, 50, 54)
        eye_bg_right = (65, 36, 81, 54)
        draw.rectangle(eye_bg_left, fill=(255, 252, 214, 255))
        draw.rectangle(eye_bg_right, fill=(255, 252, 214, 255))

        if phase == 8:
            draw.rectangle((36, 43, 48, 48), fill=(28, 22, 30, 255))
            draw.rectangle((67, 43, 79, 48), fill=(28, 22, 30, 255))
        else:
            pupil_dx = [-1, -1, 0, 0, 1, 1, 0, -1, 0, -1][phase]
            draw.rectangle((37 + pupil_dx, 38, 48 + pupil_dx, 52), fill=(28, 22, 30, 255))
            draw.rectangle((68 + pupil_dx, 38, 79 + pupil_dx, 52), fill=(28, 22, 30, 255))
            draw.rectangle((40 + pupil_dx, 40, 44 + pupil_dx, 47), fill=(255, 255, 245, 255))
            draw.rectangle((71 + pupil_dx, 40, 75 + pupil_dx, 47), fill=(255, 255, 245, 255))

        paste_scaled(canvas, cat, breath_w, breath_h, x, y)

    elif state == "listen":
        phase = frame % 8
        y = [-1, -2, -1, 0, -1, -2, -1, 0][phase]
        mouth_h = 3 + (phase % 4)
        draw.rectangle((51, 58, 58, 60 + mouth_h), fill=(28, 22, 30, 255))
        canvas.alpha_composite(cat, (0, y))
        cd = ImageDraw.Draw(canvas)
        outline = (28, 22, 30, 255)
        headset = (72, 226, 255, 255)
        headset_light = (191, 248, 255, 255)
        amp = [2, 4, 6, 8, 6, 4, 2, 5][phase]

        # Headphones: bold arc over ears plus two padded ear cups.
        cd.arc((24, 10, 84, 62), 198, 342, fill=outline, width=7)
        cd.arc((25, 11, 83, 61), 198, 342, fill=headset, width=4)
        cd.rectangle((22, 38, 34, 63), fill=outline)
        cd.rectangle((74, 38, 86, 63), fill=outline)
        cd.rectangle((25, 41, 33, 60), fill=headset)
        cd.rectangle((75, 41, 83, 60), fill=headset)
        cd.rectangle((28, 43, 31, 49), fill=headset_light)
        cd.rectangle((77, 43, 80, 49), fill=headset_light)

        # Pulsing side waves and a tiny live level meter make LISTEN read instantly.
        cd.arc((6 - amp, 42 - amp, 30 + amp, 70 + amp), 292, 68, fill=headset, width=3)
        cd.arc((78 - amp, 42 - amp, 102 + amp, 70 + amp), 112, 248, fill=headset, width=3)
        meter = [14, 22, 31, 40, 34, 25, 18, 36][phase]
        cd.rectangle((34, 100, 76, 104), fill=outline)
        cd.rectangle((36, 101, 36 + meter, 103), fill=headset)

    elif state == "yes":
        y = [0, -3, -1, 0][frame % 4]
        canvas.alpha_composite(cat, (0, y))
        cd = ImageDraw.Draw(canvas)
        color = (61, 230, 92, 255)
        off = frame % 2
        cd.line((72, 28 + off, 84, 40 + off, 103, 20 + off), fill=(28, 22, 30, 255), width=7)
        cd.line((72, 28 + off, 84, 40 + off, 103, 20 + off), fill=color, width=4)

    elif state == "no":
        x = [-2, 2, -1, 0][frame % 4]
        canvas.alpha_composite(cat, (x, 0))
        cd = ImageDraw.Draw(canvas)
        color = (245, 76, 76, 255)
        cd.line((78, 20, 101, 43), fill=(28, 22, 30, 255), width=8)
        cd.line((101, 20, 78, 43), fill=(28, 22, 30, 255), width=8)
        cd.line((78, 20, 101, 43), fill=color, width=5)
        cd.line((101, 20, 78, 43), fill=color, width=5)

    elif state == "error":
        x = [-2, 1, -1, 2, -1, 0][frame % 6]
        draw.rectangle((36, 40, 47, 51), fill=(28, 22, 30, 255))
        draw.rectangle((67, 40, 78, 51), fill=(28, 22, 30, 255))
        canvas.alpha_composite(cat, (x, 0))
        cd = ImageDraw.Draw(canvas)
        color = (255, 190, 64, 255) if frame % 2 else (255, 95, 72, 255)
        cd.rectangle((90, 14, 95, 36), fill=(28, 22, 30, 255))
        cd.rectangle((91, 15, 94, 33), fill=color)
        cd.rectangle((90, 40, 95, 45), fill=color)

    else:
        canvas.alpha_composite(cat, (0, 0))

    return canvas


def make_sheet(base_path: Path, out_dir: Path, state: str, count: int) -> Path:
    base = Image.open(base_path).convert("RGBA")
    if base.size != (FRAME, FRAME):
        raise ValueError(f"expected {FRAME}x{FRAME}, got {base.size}")

    sheet = Image.new("RGBA", (FRAME * count, FRAME), (255, 255, 255, 0))
    for frame in range(count):
        sheet.alpha_composite(make_frame(base, state, frame), (frame * FRAME, 0))

    out_dir.mkdir(parents=True, exist_ok=True)
    out = out_dir / f"cat_{state}_sheet.png"
    sheet.save(out)
    return out


def main(argv: list[str]) -> int:
    if len(argv) != 3:
        print(f"Usage: {argv[0]} <base-cat-108.png> <out-dir>", file=sys.stderr)
        return 2
    base = Path(argv[1])
    out_dir = Path(argv[2])
    for state, count in STATE_FRAMES.items():
        out = make_sheet(base, out_dir, state, count)
        print(out)
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv))
