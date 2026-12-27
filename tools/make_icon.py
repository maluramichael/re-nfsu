"""Draws the icon of re-nfsu (app/nfsu.ico): own drawing, nothing from the game.

    uv run --no-project --with pillow python -I tools/make_icon.py [--out app/nfsu.ico] [--preview preview.png] [--png docs/images/icon.png]

A dark asphalt tile with a slanted neon "U", speed lines and the red "re" badge, so that program, window and task bar show
that our engine runs and not the original. At 16 and 24 px only the badge is readable, there it is the whole tile. The
result is committed, so the build does not depend on the fonts of the machine (needs Arial).
All sizes are 32 bit BMP with an AND mask: rc.exe of SDK 7.1A refuses PNG entries (RC2176 "old DIB").
"""
from __future__ import annotations

import argparse
import struct
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

REPO = Path(__file__).resolve().parent.parent
SIZES = (16, 24, 32, 48, 256)
FINE = 8  # drawn this many times larger, then scaled down
RED, WHITE, EDGE = (196, 30, 36), (255, 255, 255), (8, 10, 16)
BOLD = ("arialbd.ttf", "Arial Bold.ttf", "Arial_Bold.ttf")
BOLD_ITALIC = ("arialbi.ttf", "Arial Bold Italic.ttf", "Arial_Bold_Italic.ttf")


def font(names: tuple[str, ...]) -> ImageFont.FreeTypeFont:
    for name in names:
        try:
            return ImageFont.truetype(name, 1000)
        except OSError:
            pass
    raise SystemExit(f"font not found: {', '.join(names)}")


def gradient(side: int, y0: float, y1: float, top: tuple, bottom: tuple) -> Image.Image:
    """Vertical, from top at y0 to bottom at y1."""
    column = Image.new("RGB", (1, side))
    for y in range(side):
        t = min(1.0, max(0.0, (y - y0) / (y1 - y0)))
        column.putpixel((0, y), tuple(round(a + (b - a) * t) for a, b in zip(top, bottom)))
    return column.resize((side, side))


def text_mask(side: int, text: str, names: tuple[str, ...], x: float, y: float, w: float, h: float) -> Image.Image:
    """The text scaled into the middle of the box, whatever the metrics of the font."""
    letters = font(names)
    left, top, right, bottom = letters.getbbox(text)
    glyphs = Image.new("L", (right - left, bottom - top))
    ImageDraw.Draw(glyphs).text((-left, -top), text, font=letters, fill=255)
    k = min(w / glyphs.width, h / glyphs.height)
    glyphs = glyphs.resize((max(1, round(glyphs.width * k)), max(1, round(glyphs.height * k))), Image.LANCZOS)
    mask = Image.new("L", (side, side))
    mask.paste(glyphs, (round(x + (w - glyphs.width) / 2), round(y + (h - glyphs.height) / 2)))
    return mask


def rounded(side: int, box: tuple, radius: float) -> Image.Image:
    mask = Image.new("L", (side, side))
    ImageDraw.Draw(mask).rounded_rectangle(box, radius, fill=255)
    return mask


def bordered(image: Image.Image, box: tuple, radius: float, line: float, color: tuple, fill) -> None:
    """A rounded rectangle whose line lies half outside and half inside of the box, as a pen draws it."""
    x0, y0, x1, y1 = box
    half = line / 2
    image.paste(color, mask=rounded(image.width, (x0 - half, y0 - half, x1 + half, y1 + half), radius + half))
    image.paste(fill, mask=rounded(image.width, (x0 + half, y0 + half, x1 - half, y1 - half), max(0, radius - half)))


def frame(size: int) -> Image.Image:
    s = size * FINE
    image = Image.new("RGBA", (s, s))
    inset, line = max(0.5 * FINE, s / 32), max(FINE, s / 24)
    tile = (inset, inset, s - inset, s - inset)
    if size <= 24:
        bordered(image, tile, s * 0.18, line, EDGE, RED)
        pad = s * 0.16
        image.paste(WHITE, mask=text_mask(s, "re", BOLD, pad, pad * 1.3, s - 2 * pad, s - 2.6 * pad))
    else:
        bordered(image, tile, s * 0.18, line, EDGE, gradient(s, 0, s, (46, 52, 72), (12, 14, 22)))
        neon = gradient(s, s * 0.07, s * 0.54, (150, 250, 255), (0, 140, 230))
        light = text_mask(s, "U", BOLD_ITALIC, s * 0.34, s * 0.07, s * 0.54, s * 0.47)
        for i in range(3):
            x, y = s * (0.33 - 0.02 * i), s * (0.14 + 0.12 * i)
            ImageDraw.Draw(light).rectangle((x - s * (0.22 - 0.05 * i), y, x, y + max(FINE, s * 0.05)), fill=255)
        image.paste(neon, mask=light)
        w, h = s * 0.58, s * 0.38
        x, y = s * 0.94 - w, s * 0.94 - h
        bordered(image, (x, y, x + w, y + h), h * 0.28, max(FINE, s / 32), WHITE, RED)
        image.paste(WHITE, mask=text_mask(s, "re", BOLD, x + w * 0.16, y + h * 0.2, w * 0.68, h * 0.56))
    return image.resize((size, size), Image.BOX)


def bmp_entry(image: Image.Image) -> bytes:
    """BITMAPINFOHEADER with double height, BGRA from the bottom up, then the AND mask with one bit per pixel."""
    s = image.width
    row = (s + 31) // 32 * 4
    clear = image.getchannel("A").point(lambda a: 255 if a < 128 else 0).convert("1", dither=Image.Dither.NONE)
    pixels = image.tobytes("raw", "BGRA", 0, -1)
    return struct.pack("<IiiHHIIiiII", 40, s, 2 * s, 1, 32, 0, len(pixels) + row * s, 0, 0, 0, 0) + pixels + clear.tobytes(
        "raw", "1", row, -1)


def ico(frames: list[Image.Image]) -> bytes:
    entries = [bmp_entry(image) for image in frames]
    head, offset = struct.pack("<HHH", 0, 1, len(entries)), 6 + 16 * len(entries)
    for image, entry in zip(frames, entries):
        side = image.width % 256  # 0 means 256
        head += struct.pack("<BBBBHHII", side, side, 0, 0, 1, 32, len(entry), offset)
        offset += len(entry)
    return head + b"".join(entries)


def preview(frames: list[Image.Image]) -> Image.Image:
    """All sizes side by side on grey and on black, small ones enlarged up to 8 times without smoothing."""
    sheet = Image.new("RGB", (272 * len(frames), 544), (200, 200, 200))
    sheet.paste((0, 0, 0), (0, 272, sheet.width, 544))
    for i, image in enumerate(frames):
        large = image.resize((image.width * min(8, 256 // image.width),) * 2, Image.NEAREST)
        for y in (8, 280):
            sheet.paste(large, (272 * i + 8, y), large)
    return sheet


def main() -> None:
    p = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    p.add_argument("--out", type=Path, default=REPO / "app/nfsu.ico")
    p.add_argument("--preview", type=Path)
    p.add_argument("--png", type=Path, help="256 px for the README")
    o = p.parse_args()
    frames = [frame(size) for size in SIZES]
    o.out.write_bytes(ico(frames))
    print(f"wrote {o.out} ({o.out.stat().st_size} bytes, {', '.join(map(str, SIZES))} px)")
    if o.png:
        frames[-1].save(o.png)
    if o.preview:
        preview(frames).save(o.preview)


if __name__ == "__main__":
    main()
