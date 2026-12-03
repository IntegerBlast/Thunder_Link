"""Dessine en PNG ce que l'interface envoie a l'ecran (polices approchees).
   UI_DUMP=ui.txt python run_tests.py ; python apercu.py ui.txt apercu.png"""
import os
import re
import sys
from PIL import Image, ImageDraw, ImageFont

F = {0: ImageFont.truetype("arial.ttf", 32), 1: ImageFont.truetype("arial.ttf", 53), 2: ImageFont.truetype("arial.ttf", 18)}


# Largeurs reelles des polices de l'ecran
src = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "src", "ui", "Fonts.h")).read()
WIDTH = [list(map(int, x.split(","))) if x else [] for x in re.findall(r"^    \{([\d,]+?),?\},", src, re.M)]


def advance(ch, f):
    return WIDTH[f][ord(ch) - 32]


def col(v):
    v = int(v)
    return ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)


pages = []
img = None
for raw in open(sys.argv[1], encoding="latin-1"):
    c = raw.rstrip("\n")
    if c.startswith("PAGE"):
        pages.append([c[5:], []])
        continue
    pages[-1][1].append(c)
out = []
for name, cmds in pages:
    img = Image.new("RGB", (800, 480))
    d = ImageDraw.Draw(img)
    for c in cmds:
        op, _, a = c.partition(" ")
        if op == "xstr":
            m = re.match(r'(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),(\d+),(\d),1,1,"(.*)"', a)
            x, y, w, h, f, fg, bg, xc = map(int, m.groups()[:8])
            d.rectangle([x, y, x + w - 1, y + h - 1], fill=col(bg))
            t = m[9] if f == 2 else m[9].encode("latin-1").decode("utf-8")
            tw = sum(advance(ch, f) for ch in t)
            sub = Image.new("RGB", (w, h), col(bg))
            px = max(0, (w - tw) / 2) if xc else 0
            for ch in t:
                # Chaque caractere centre dans sa largeur reelle.
                ImageDraw.Draw(sub).text((px + advance(ch, f) / 2, h / 2 + {0: 12, 1: 19, 2: 6}[f]), ch, font=F[f], fill=col(fg), anchor="ms")
                px += advance(ch, f)
            img.paste(sub, (x, y))
            if tw > w:
                print("texte trop large :", name, t, tw, ">", w)
            continue
        if op not in ("fill", "line", "draw", "cirs", "cir"):
            continue
        v = list(map(int, a.split(",")))
        k = col(v[-1])
        if op == "fill":
            d.rectangle([v[0], v[1], v[0] + v[2] - 1, v[1] + v[3] - 1], fill=k)
        elif op == "line":
            d.line(v[:4], fill=k)
        elif op == "draw":
            d.rectangle(v[:4], outline=k)
        else:
            x, y, r = v[:3]
            d.ellipse([x - r, y - r, x + r, y + r], **({"fill": k} if op == "cirs" else {"outline": k}))
    out.append(img)
W = Image.new("RGB", (1620, 500 * ((len(out) + 1) // 2)), (90, 90, 90))
for i, im in enumerate(out):
    W.paste(im, (5 + (i % 2) * 810, 10 + (i // 2) * 500))
W.save(sys.argv[2])

# 3e argument : une image par page dans ce dossier
if len(sys.argv) > 3:
    import os
    os.makedirs(sys.argv[3], exist_ok=True)
    for (name, _), im in zip(pages, out):
        im.save(os.path.join(sys.argv[3], name + ".png"))
