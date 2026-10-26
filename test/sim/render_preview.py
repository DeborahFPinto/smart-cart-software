#!/usr/bin/env python3
"""Pré-visualização APROXIMADA da tela: repete as operações de desenho gravadas pelo simulador.
Fontes reais da placa (Font2/Font4) são trocadas por DejaVu Sans Mono; a escala é só indicativa.
Uso: render_preview.py ops.json saida.png"""
import json
import sys

from PIL import Image, ImageDraw, ImageFont

ops = json.load(open(sys.argv[1]))
W, H = 480, 320


def rgb(c):
    r = (c >> 11) & 0x1F
    g = (c >> 5) & 0x3F
    b = c & 0x1F
    return (r * 255 // 31, g * 255 // 63, b * 255 // 31)


img = Image.new("RGB", (W, H), (0, 0, 0))
d = ImageDraw.Draw(img)
FONT = "/usr/share/fonts/truetype/dejavu/DejaVuSansMono.ttf"
for o in ops:
    k = o["k"]
    if k == "fill":
        d.rectangle([o["x"], o["y"], o["x"] + o["w"] - 1, o["y"] + o["h"] - 1], fill=rgb(o["c"]))
    elif k == "rect":
        d.rectangle([o["x"], o["y"], o["x"] + o["w"] - 1, o["y"] + o["h"] - 1], outline=rgb(o["c"]))
    elif k == "hline":
        d.line([o["x"], o["y"], o["x"] + o["w"] - 1, o["y"]], fill=rgb(o["c"]))
    elif k == "text":
        base = 14 if o["font"] == "Font2" else 24
        try:
            f = ImageFont.truetype(FONT, int(base * o["size"]))
        except Exception:
            f = ImageFont.load_default()
        d.text((o["x"], o["y"]), o["s"], font=f, fill=rgb(o["c"]))
img.save(sys.argv[2])
print("ok", sys.argv[2])
