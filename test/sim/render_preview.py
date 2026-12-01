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
import glob
MONO = (glob.glob("/usr/share/fonts/**/DejaVuSansMono.ttf", recursive=True) +
        glob.glob("/usr/share/fonts/**/NotoSansMono-Regular.ttf", recursive=True) +
        glob.glob("C:/Windows/Fonts/consola.ttf") + [None])[0]
SANS = (glob.glob("/usr/share/fonts/**/NimbusSans-Regular.otf", recursive=True) +
        glob.glob("C:/Windows/Fonts/arial.ttf") + [None])[0]
SANSB = (glob.glob("/usr/share/fonts/**/NimbusSans-Bold.otf", recursive=True) +
         glob.glob("C:/Windows/Fonts/arialbd.ttf") + [None])[0]


def fonte(nome, size):
    # FreeSans<N>pt7b ~ Nimbus Sans com tamanho ~2*N px (mesma altura de maiúscula)
    if nome.startswith("FreeSans"):
        bold = "Bold" in nome
        pt = int("".join(ch for ch in nome if ch.isdigit()))
        path, px = (SANSB if bold else SANS), int(pt * 2 * size)
    else:
        path, px = MONO, int((14 if nome == "Font2" else 24) * size)
    try:
        return ImageFont.truetype(path, px)
    except Exception:
        return ImageFont.load_default()


for o in ops:
    k = o["k"]
    if k == "fill":
        d.rectangle([o["x"], o["y"], o["x"] + o["w"] - 1, o["y"] + o["h"] - 1], fill=rgb(o["c"]))
    elif k == "rect":
        d.rectangle([o["x"], o["y"], o["x"] + o["w"] - 1, o["y"] + o["h"] - 1], outline=rgb(o["c"]))
    elif k == "hline":
        d.line([o["x"], o["y"], o["x"] + o["w"] - 1, o["y"]], fill=rgb(o["c"]))
    elif k == "vline":
        d.line([o["x"], o["y"], o["x"], o["y"] + o["h"] - 1], fill=rgb(o["c"]))
    elif k in ("rfill", "rrect"):
        box = [o["x"], o["y"], o["x"] + o["w"] - 1, o["y"] + o["h"] - 1]
        r = int(o["size"])
        if k == "rfill":
            d.rounded_rectangle(box, r, fill=rgb(o["c"]))
        else:
            d.rounded_rectangle(box, r, outline=rgb(o["c"]))
    elif k == "circle":
        d.ellipse([o["x"], o["y"], o["x"] + o["w"] - 1, o["y"] + o["h"] - 1], fill=rgb(o["c"]))
    elif k == "tri":
        x2, y2 = (int(v) for v in o["s"].split(","))
        d.polygon([(o["x"], o["y"]), (o["w"], o["h"]), (x2, y2)], fill=rgb(o["c"]))
    elif k == "qr":
        # só um padrão ilustrativo (o QR real é gerado pela LovyanGFX na placa)
        import random
        rnd = random.Random(o["s"])
        n = 25
        cell = o["w"] / n
        d.rectangle([o["x"], o["y"], o["x"] + o["w"], o["y"] + o["w"]], fill=(255, 255, 255))
        for i in range(n):
            for j in range(n):
                finder = (i < 7 and j < 7) or (i < 7 and j >= n - 7) or (i >= n - 7 and j < 7)
                on = (finder and (i % 6 == 0 or j % 6 == 0 or (2 <= i % 18 <= 4 and 2 <= j % 18 <= 4))) or \
                     (not finder and rnd.random() < 0.5)
                if on:
                    d.rectangle([o["x"] + j * cell, o["y"] + i * cell, o["x"] + (j + 1) * cell - 1,
                                 o["y"] + (i + 1) * cell - 1], fill=(0, 0, 0))
    elif k == "text":
        d.text((o["x"], o["y"]), o["s"], font=fonte(o["font"], o["size"]), fill=rgb(o["c"]))
img.save(sys.argv[2])
print("ok", sys.argv[2])
