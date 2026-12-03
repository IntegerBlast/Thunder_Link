"""Genere Guide_module_SD.pdf (broches lues dans src/Config.h).  pip install reportlab"""
def _version():
    import os, sys
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
    try:
        import version
        return version.version()
    except Exception:
        return "?"
SIGNATURE = "Thunder Link %s par @CreatyBin" % _version()
import os
import re
from reportlab.lib.pagesizes import A4
from reportlab.lib.colors import HexColor, white
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas
from reportlab.platypus import Paragraph

here = os.path.dirname(os.path.abspath(__file__))
cfg = open(os.path.join(here, "..", "src", "Config.h"), encoding="utf-8").read()
PIN = {n: int(re.search(r"PIN_SD_%s\s*=\s*(\d+)" % n, cfg)[1]) for n in ("SCK", "MOSI", "MISO", "CS")}
pdfmetrics.registerFont(TTFont("A", r"C:\Windows\Fonts\arial.ttf"))
pdfmetrics.registerFont(TTFont("B", r"C:\Windows\Fonts\arialbd.ttf"))
pdfmetrics.registerFontFamily("A", normal="A", bold="B", italic="A", boldItalic="B")
W, H = A4
M = 45
body = ParagraphStyle("b", fontName="A", fontSize=10, leading=14, textColor=HexColor("#1b1e25"))
c = canvas.Canvas(os.path.join(here, "Guide_module_SD.pdf"), pagesize=A4)
c.setTitle("Thunder Link - Module microSD")
y = H - 60


def title(t, size=20, col="#0b7a43"):
    global y
    c.setFillColor(HexColor(col))
    c.setFont("B", size)
    c.drawString(M, y, t)
    y -= size + 4


def para(t, x=M, gap=5):
    global y
    p = Paragraph(t, body)
    _, h = p.wrap(W - M - x, 900)
    if y - h < 40:
        print("DEBORDE", t[:40])
    p.drawOn(c, x, y - h + 10)
    y -= h + gap


def steps(rows):
    global y
    for i, t in enumerate(rows):
        c.setFillColor(HexColor("#0b7a43"))
        c.setFont("B", 10)
        c.drawString(M, y - 0.5, "%d." % (i + 1))
        para(t, x=M + 20)


title("Ajouter le module microSD")
para(SIGNATURE + ". Ce module sert au <b>lecteur de fichiers MIDI</b> (menu LECTEUR). <b>Le support de la carte microSD n'est pas encore fait</b> : ce guide prépare le câblage pour la suite.")
y -= 4
title("Matériel", 13)
para("- Module <b>microSD en SPI</b>. Le plus simple : un module <b>3,3 V</b> (signaux directs, sans régulateur).<br/>"
     "- Modules à régulateur et puce 74LVC125 (souvent vendus « 5 V ») : alimenter leur VCC en <b>5 V</b> ; leurs signaux restent en 3,3 V. Le vérifier au multimètre avant de brancher MISO.<br/>"
     "- 2 résistances de <b>10 k</b>, 1 condensateur 100 nF et 1 de 10 µF, fils de moins de 15 cm.<br/>"
     "- Carte microSD de 32 Go au plus, formatée en <b>FAT32</b>.")

y -= 6
title("Câblage", 13)
# schema
top = y - 4
rows = [("3V3 (ou 5V, voir ci-dessus)", "VCC", "#b91c1c", "100 nF + 10 µF vers GND, près du module"), ("GND", "GND", "#111827", "masse commune"),
        ("GPIO%d" % PIN["SCK"], "SCK / CLK", "#1d4ed8", ""), ("GPIO%d" % PIN["MOSI"], "MOSI / DI", "#0f766e", ""),
        ("GPIO%d" % PIN["MISO"], "MISO / DO", "#7e22ce", "10 k vers 3,3 V, indispensable"), ("GPIO%d" % PIN["CS"], "CS / SS", "#c2410c", "10 k vers 3,3 V")]
h = 30 * len(rows) + 14
c.setFillColor(HexColor("#1f2937"))
c.roundRect(M, top - h, 160, h, 6, stroke=0, fill=1)
c.roundRect(M + 270, top - h, 100, h, 6, stroke=0, fill=1)
c.setFillColor(white)
for i, (a, b, col, note) in enumerate(rows):
    yy = top - 24 - i * 30
    c.setStrokeColor(HexColor(col))
    c.setLineWidth(2)
    c.line(M + 160, yy + 3, M + 270, yy + 3)
    c.setFillColor(white)
    c.setFont("B", 9.5)
    c.drawRightString(M + 152, yy, a)
    c.drawString(M + 280, yy, b)
    c.setFillColor(HexColor("#b45309"))
    c.setFont("A", 8.5)
    c.drawString(M + 378, yy, note)
c.setFillColor(HexColor("#4b5563"))
c.setFont("B", 9)
c.drawCentredString(M + 80, top + 5, "ESP32")
c.drawCentredString(M + 320, top + 5, "Module microSD")
y = top - h - 20
para("GPIO%d est une entrée sans résistance interne : sans ses 10 k, la lecture est aléatoire. Ne pas déplacer ces fils vers GPIO0, 2, 5, 12 ou 15 : ils changent le démarrage de la carte." % PIN["MISO"])

title("Pas à pas, tout débranché", 13)
steps(["<b>Débrancher l'USB et l'alimentation.</b> Bobines débranchées.",
       "Câbler VCC, GND, SCK, MOSI, MISO, CS, puis les deux résistances et les condensateurs.",
       "Au multimètre : pas de court-circuit entre VCC et GND, ni entre deux fils voisins.",
       "Rebrancher <b>sans</b> carte SD. Mesurer : VCC à sa valeur (3,3 V ou 5 V), GPIO%d et GPIO%d à 3,3 V, <b>aucun signal au-dessus de 3,3 V</b>." % (PIN["MISO"], PIN["CS"]),
       "L'écran doit s'afficher comme d'habitude et les sorties rester à 0. Sinon, débrancher et revoir le câblage.",
       "Débrancher, insérer la carte SD, rebrancher : même vérification."])

c.showPage()
y = H - 60
title("Préparer la carte SD", 13)
para("- Formater en FAT32 (Windows : clic droit, Formater, FAT32). Cela efface la carte.<br/>"
     "- Créer un dossier <b>MIDI</b> à la racine et y mettre les fichiers <b>.mid</b> (formats 0 et 1).<br/>"
     "- Noms courts, sans accents de préférence.")
y -= 4
title("En cas de problème", 13)
para("<b>La carte ESP32 ne démarre plus :</b> débrancher le module ; si elle repart, chercher un court-circuit ou une alimentation trop faible (une microSD peut demander 100 mA).<br/>"
     "<b>L'écran s'affiche mal ou redémarre :</b> alimentation insuffisante, ajouter les condensateurs, alimenter l'écran à part.<br/>"
     "<b>Plus tard, carte illisible :</b> fils trop longs, 10 k absents, carte non FAT32, module 5 V alimenté en 3,3 V.<br/>"
     "<b>Près d'une bobine :</b> fils courts et torsadés avec la masse, boîtier métallique relié à la masse.")
y -= 4
title("Quand c'est câblé", 13)
para("Copier deux ou trois fichiers .mid simples à la racine (ou dans un dossier <b>midi</b>), insérer la carte, ouvrir LECTEUR. <b>Le lecteur sur carte microSD n'est pas encore fait</b> : ce guide prépare seulement le câblage.")
c.save()
