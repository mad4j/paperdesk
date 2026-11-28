"""Genera src/watermark_data.h dall'icona del sito Fortune.

Uso:  python tools/make_watermark.py [URL_O_FILE] [DIMENSIONE]

L'icona (PNG con trasparenza) diventa una maschera a 4 bit per pixel: il peso
0-15 e' trasparenza x scurezza, cosi' il fumetto nero su fondo trasparente
diventa 15 sul tratto e 0 altrove. Due pixel per byte, il primo nel nibble alto.
Richiede Pillow.
"""
import io
import sys
import urllib.request
from pathlib import Path

from PIL import Image

DEFAULT_SRC = "https://mad4j.github.io/fortune-js/watermark-512x512.png"
DEFAULT_SIZE = 200


def load(src):
    if src.startswith("http"):
        with urllib.request.urlopen(src) as r:
            return Image.open(io.BytesIO(r.read())).convert("RGBA")
    return Image.open(src).convert("RGBA")


def main():
    src = sys.argv[1] if len(sys.argv) > 1 else DEFAULT_SRC
    size = int(sys.argv[2]) if len(sys.argv) > 2 else DEFAULT_SIZE

    img = load(src)
    # peso (0-255) = trasparenza x scurezza; si ridimensiona il peso, non i colori
    weight = Image.new("L", img.size)
    px_in, px_out = img.load(), weight.load()
    for y in range(img.height):
        for x in range(img.width):
            r, g, b, a = px_in[x, y]
            lum = (0.299 * r + 0.587 * g + 0.114 * b) / 255
            px_out[x, y] = round(a * (1 - lum))
    weight = weight.resize((size, size), Image.LANCZOS)

    levels = [round(v * 15 / 255) for v in weight.getdata()]
    if len(levels) % 2:
        levels.append(0)
    packed = [(levels[i] << 4) | levels[i + 1] for i in range(0, len(levels), 2)]

    lines = []
    for i in range(0, len(packed), 16):
        lines.append("    " + ", ".join(f"0x{b:02X}" for b in packed[i:i + 16]) + ",")

    out = Path(__file__).resolve().parent.parent / "src" / "watermark_data.h"
    out.write_text(
        "// Generato da tools/make_watermark.py: non modificare a mano.\n"
        "#pragma once\n\n"
        "#include <stdint.h>\n\n"
        f"constexpr int WATERMARK_SIZE = {size};\n\n"
        "// Peso 0-15 a 4 bit per pixel, due pixel per byte (il primo nel nibble alto).\n"
        "static const uint8_t WATERMARK[] = {\n" + "\n".join(lines) + "\n};\n",
        encoding="utf-8",
    )
    print(f"scritto {out} ({len(packed)} byte, {size}x{size})")


if __name__ == "__main__":
    main()
