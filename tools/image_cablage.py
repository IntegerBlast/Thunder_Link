"""Image du README : la vue d'ensemble du cablage, decoupee dans docs/Plans_de_cablage.pdf.

    pip install pymupdf
    python docs/make_wiring.py        (si les broches ont change)
    python tools/image_cablage.py     -> docs/images/cablage.png
"""
import os
import sys

import pymupdf

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))


def main():
    pdf = sys.argv[1] if len(sys.argv) > 1 else os.path.join(ROOT, "docs", "Plans_de_cablage.pdf")
    out = sys.argv[2] if len(sys.argv) > 2 else os.path.join(ROOT, "docs", "images", "cablage.png")
    page = pymupdf.open(pdf)[0]
    top = page.search_for("Vue d'ensemble")[-1].y0 - 6  # le titre (la recherche ignore la casse : [0] = l'intro)
    bottom = page.search_for("Toutes les liaisons")[0].y0 - 6
    clip = pymupdf.Rect(28, top, page.rect.width - 28, bottom)
    os.makedirs(os.path.dirname(out), exist_ok=True)
    page.get_pixmap(dpi=170, clip=clip).save(out)
    print("image :", out)


if __name__ == "__main__":
    main()
