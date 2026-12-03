"""Genere Guide_arret_urgence.pdf (broche lue dans src/Config.h).  pip install reportlab"""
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

from reportlab.lib.colors import HexColor, white
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas
from reportlab.platypus import Paragraph

here = os.path.dirname(os.path.abspath(__file__))
cfg = open(os.path.join(here, "..", "src", "Config.h"), encoding="utf-8").read()
PIN = int(re.search(r"PIN_ESTOP\s*=\s*(\d+)", cfg)[1])
FITTED = re.search(r"#define ESTOP_FITTED (\d)", cfg)[1] == "1"

pdfmetrics.registerFont(TTFont("A", r"C:\Windows\Fonts\arial.ttf"))
pdfmetrics.registerFont(TTFont("B", r"C:\Windows\Fonts\arialbd.ttf"))
pdfmetrics.registerFontFamily("A", normal="A", bold="B", italic="A", boldItalic="B")
W, H = A4
M = 42
INK, GREEN, RED, AMBER, GREY = (HexColor(x) for x in ("#1b1e25", "#0b7a43", "#c81e1e", "#c77700", "#6b7280"))
body = ParagraphStyle("b", fontName="A", fontSize=10, leading=14, textColor=INK)
c = canvas.Canvas(os.path.join(here, "Guide_arret_urgence.pdf"), pagesize=A4)
c.setTitle("Thunder Link - Arrêt d'urgence physique")
c.setAuthor("@CreatyBin")
y = 0
page_no = 0


def new_page(title):
    global y, page_no
    if page_no:
        c.showPage()
    page_no += 1
    c.setFillColor(RED)
    c.rect(0, H - 6, W, 6, stroke=0, fill=1)
    c.setFont("B", 20)
    c.drawString(M, H - 46, title)
    c.setFont("A", 9)
    c.setFillColor(GREY)
    c.drawString(M, H - 62, SIGNATURE + " - broche lue dans src/Config.h")
    c.drawRightString(W - M, 24, "Arrêt d'urgence  -  page %d" % page_no)
    y = H - 84


def para(t, x=M, gap=5, style=body):
    global y
    p = Paragraph(t, style)
    _, h = p.wrap(W - M - x, 900)
    if y - h < 40:
        print("DEBORDE", page_no, t[:40])
    p.drawOn(c, x, y - h)
    y -= h + gap


def heading(t):
    global y
    y -= 6
    c.setFillColor(GREEN)
    c.setFont("B", 13)
    c.drawString(M, y - 12, t)
    y -= 22


def steps(rows):
    global y
    for i, t in enumerate(rows):
        c.setFillColor(GREEN)
        c.setFont("B", 10)
        c.drawString(M, y - 11, "%d." % (i + 1))
        para(t, x=M + 18)


def box(t, col=RED):
    global y
    p = Paragraph(t, ParagraphStyle("w", parent=body, textColor=col))
    _, h = p.wrap(W - 2 * M - 16, 900)
    c.setStrokeColor(col)
    c.setLineWidth(1.2)
    c.rect(M, y - h - 8, W - 2 * M, h + 10, stroke=1, fill=0)
    p.drawOn(c, M + 8, y - h - 3)
    y -= h + 18


# --------------------------------------------------------------- cartes
L38 = ["3V3", "EN", 36, 39, 34, 35, 32, 33, 25, 26, 27, 14, 12, "GND", 13, 9, 10, 11, "5V"]
R38 = ["GND", 23, 22, 1, 3, 21, "GND", 19, 18, 5, 17, 16, 4, 0, 2, 15, 8, 7, 6]
L30 = ["EN", 36, 39, 34, 35, 32, 33, 25, 26, 27, 14, 12, 13, "GND", "VIN"]
R30 = [23, 22, 1, 3, 21, 19, 18, 5, 17, 16, 4, 2, 15, "GND", "3V3"]
SILK30 = {36: "VP", 39: "VN", 1: "TX0", 3: "RX0", 17: "TX2", 16: "RX2"}
SILK38 = {36: "VP", 39: "VN", 1: "TX", 3: "RX", 9: "SD2", 10: "SD3", 11: "CMD", 8: "SD1", 7: "SD0", 6: "CLK"}


def board(x, top, title, left, right, silk, d_prefix):
    """Carte vue de dessus, USB en bas. Surligne GPIO34, 3V3 et GND."""
    pitch = 17
    n = max(len(left), len(right))
    h = n * pitch + 40
    w = 170
    c.setFillColor(HexColor("#1f2d3d"))
    c.roundRect(x, top - h, w, h, 6, stroke=0, fill=1)
    c.setFillColor(HexColor("#c9d1d9"))
    c.rect(x + w / 2 - 22, top - h - 6, 44, 14, stroke=0, fill=1)  # USB
    c.setFillColor(white)
    c.setFont("B", 7)
    c.drawCentredString(x + w / 2, top - h + 10, "USB")
    c.setFillColor(HexColor("#2e4a66"))
    c.rect(x + 40, top - 70, w - 80, 46, stroke=0, fill=1)
    c.setFillColor(white)
    c.setFont("A", 7)
    c.drawCentredString(x + w / 2, top - 50, "ESP32")
    c.setFont("B", 10)
    c.setFillColor(INK)
    c.drawCentredString(x + w / 2, top + 10, title)

    def label(p):
        if isinstance(p, str):
            return p
        return silk.get(p, "%s%d" % (d_prefix, p))

    for side, pins in ((0, left), (1, right)):
        for i, p in enumerate(pins):
            py = top - 18 - i * pitch
            px = x + 8 if side == 0 else x + w - 8
            hit = p == PIN
            col = AMBER if hit else RED if p == "3V3" else HexColor("#111111") if p == "GND" else None
            c.setFillColor(col or HexColor("#d4af37"))
            c.circle(px, py, 4.2 if col else 3.2, stroke=0, fill=1)
            t = label(p)
            c.setFont("B" if col else "A", 7.5)
            c.setFillColor(white if not col else (AMBER if hit else HexColor("#ff8a8a") if p == "3V3" else HexColor("#e5e7eb")))
            if side == 0:
                c.drawString(px + 7, py - 2.5, t)
            else:
                c.drawRightString(px - 7, py - 2.5, t)
            if hit:
                # Fleche vers la broche
                ax = x - 8 if side == 0 else x + w + 8
                c.setStrokeColor(AMBER)
                c.setLineWidth(2)
                c.line(ax, py, px - 6 if side == 0 else px + 6, py)
                c.setFont("B", 9)
                c.setFillColor(AMBER)
                if side == 0:
                    c.drawRightString(ax - 4, py - 3, "ARRÊT D'URGENCE")
                else:
                    c.drawString(ax + 4, py - 3, "ARRÊT D'URGENCE")
    return h


# ================================================================== page 1
new_page("Ajouter l'arrêt d'urgence physique")
para("Un bouton « coup de poing » à contacts <b>normalement fermés</b>. Bouton relâché : le contact est fermé, l'interrupteur peut fonctionner. "
     "Bouton enfoncé, fil coupé ou débranché : contact ouvert, <b>arrêt immédiat et toutes les bobines désarmées</b>. Rien ne repart seul.")
para("Votre carte : <b>ESP32 38 broches</b> (DevKitC). La broche est <b>GPIO%d</b>, marquée <b>%d</b> (parfois IO%d ou D%d), "
     "<b>5e broche du côté gauche</b> en partant du haut, USB en bas. Le <b>3V3</b> (1re broche) et un <b>GND</b> (14e) sont du même côté. "
     "Entrée seule, sans tirage interne : la résistance de 10 kΩ vers GND est obligatoire." % (PIN, PIN, PIN, PIN))
top = y - 26
h2 = board(M + 200, top, "Carte 38 broches (DevKitC)", L38, R38, SILK38, "")
y = top - h2 - 26
c.setFont("A", 8.5)
c.setFillColor(GREY)
c.drawString(M, y + 6, "Vue de dessus, prise USB en bas. Ambre : GPIO%d. Rouge : 3V3. Noir : GND. Vérifier les marquages sur votre carte." % PIN)
y -= 6
heading("Matériel")
para("- Bouton coup de poing à <b>deux contacts NF</b> (bloc 2 NF, ou 1 NF + 1 NF).<br/>"
     "- Résistances : <b>10 kΩ</b> et <b>1 kΩ</b> ; condensateur <b>100 nF</b>.<br/>"
     "- Fil souple, gaine ; borniers si le bouton est loin de la carte.")

# ================================================================== page 2
new_page("Câblage")
top = y - 20


def ink(col=INK, lw=1.2):
    c.setStrokeColor(col)
    c.setFillColor(col)
    c.setLineWidth(lw)


def resistor(x, y1, y2, lab):
    ink()
    m = (y1 + y2) / 2
    c.line(x, y1, x, m + 13)
    c.line(x, m - 13, x, y2)
    c.rect(x - 4, m - 13, 8, 26, stroke=1, fill=0)
    c.setFont("A", 8)
    c.drawString(x + 8, m - 3, lab)


def gnd(x, y0):
    ink()
    c.line(x, y0, x, y0 - 6)
    for k, w in enumerate((8, 5, 2)):
        c.line(x - w, y0 - 6 - 3 * k, x + w, y0 - 6 - 3 * k)


def contact(x, y0, lab):
    ink()
    c.circle(x, y0, 2.5, stroke=1, fill=0)
    c.circle(x, y0 - 30, 2.5, stroke=1, fill=0)
    c.line(x - 6, y0 - 3, x - 6, y0 - 27)
    c.line(x - 6, y0 - 3, x, y0 - 3)
    c.line(x - 6, y0 - 27, x, y0 - 27)
    c.setDash(2, 2)
    c.line(x - 6, y0 - 15, x - 24, y0 - 15)
    c.setDash()
    c.setFont("A", 8)
    c.drawString(x + 8, y0 - 18, lab)


x0 = M + 60
ink(RED, 1.6)
c.line(x0 - 9, top, x0 + 9, top)
c.setFont("B", 8)
c.setFillColor(RED)
c.drawCentredString(x0, top + 5, "3V3 de la carte")
ink()
c.line(x0, top, x0, top - 20)
contact(x0, top - 20, "contact NF n°1")
c.line(x0, top - 52, x0, top - 70)
c.line(x0, top - 70, x0 + 20, top - 70)
c.rect(x0 + 20, top - 74, 30, 8, stroke=1, fill=0)
c.setFont("A", 8)
c.drawString(x0 + 24, top - 62, "1 kΩ")
c.line(x0 + 50, top - 70, x0 + 190, top - 70)
c.circle(x0 + 100, top - 70, 2.2, stroke=0, fill=1)
c.circle(x0 + 140, top - 70, 2.2, stroke=0, fill=1)
resistor(x0 + 100, top - 70, top - 130, "10 kΩ")
gnd(x0 + 100, top - 130)
ink()
c.line(x0 + 140, top - 70, x0 + 140, top - 96)
c.line(x0 + 132, top - 96, x0 + 148, top - 96)
c.line(x0 + 132, top - 101, x0 + 148, top - 101)
c.line(x0 + 140, top - 101, x0 + 140, top - 130)
c.drawString(x0 + 150, top - 101, "100 nF")
gnd(x0 + 140, top - 130)
c.setFont("B", 10)
c.setFillColor(AMBER)
c.drawString(x0 + 196, top - 74, "GPIO%d (broche %d)" % (PIN, PIN))
# deuxieme contact
x1 = M + 380
ink(RED, 1.6)
c.line(x1 - 9, top, x1 + 9, top)
c.setFont("B", 8)
c.setFillColor(RED)
c.drawCentredString(x1, top + 5, "+5 V des émetteurs")
ink()
c.line(x1, top, x1, top - 20)
contact(x1, top - 20, "contact NF n°2")
c.line(x1, top - 52, x1, top - 80)
c.setFont("A", 8)
c.setFillColor(RED)
c.drawString(x1 + 8, top - 78, "vers les résistances R LED")
c.drawString(x1 + 8, top - 89, "(Plans_de_cablage.pdf, page 2)")
y = top - 160
steps([
    "<b>Contact n°1</b> : un fil du <b>3V3</b> de la carte vers une borne du contact NF n°1 ; de l'autre borne, la résistance de <b>1 kΩ</b> vers <b>GPIO%d</b>." % PIN,
    "Sur GPIO%d, côté carte : <b>10 kΩ vers GND</b> (obligatoire) et <b>100 nF vers GND</b> (filtre les parasites des bobines), au plus près de la carte." % PIN,
    "<b>Contact n°2</b> (recommandé) : en série dans le <b>+5 V des émetteurs fibre</b>. Il coupe la lumière même si le programme était bloqué.",
    "Fils torsadés et éloignés des câbles de la bobine ; un fil coupé arrête (c'est voulu).",
])
heading("Contrôle avant d'activer (multimètre, sans bobine)")
steps([
    "Carte alimentée, bouton <b>relâché</b> : GPIO%d mesure environ <b>3,3 V</b> par rapport à GND." % PIN,
    "Bouton <b>enfoncé</b> : GPIO%d mesure <b>0 V</b>." % PIN,
    "Contact n°2 : 5 V présent bouton relâché, absent bouton enfoncé.",
])

# ================================================================== page 3
new_page("Activer, puis valider")
box(("<b>État actuel : arrêt d'urgence DÉSACTIVÉ dans le programme</b> (bandeau « E-STOP DÉSACTIVÉ »). "
     if not FITTED else "<b>État actuel : arrêt d'urgence activé.</b> ") +
    ("Une fois le câblage contrôlé, mettre <b>#define ESTOP_FITTED 1</b> dans src/Config.h, compiler et flasher. "
     "Avant le câblage, l'activer bloquerait tout (« E-STOP OUVERT »)." if not FITTED else
     "Sans bouton câblé, l'interrupteur reste bloqué sur « E-STOP OUVERT » : c'est voulu. "
     "Pour des essais sans bouton, bobines débranchées, ESTOP_FITTED 0 dans src/Config.h l'ignore."))
heading("Essais après activation, bobines débranchées")
steps([
    "Allumage, bouton relâché : bandeau « PRÊT » (plus de « E-STOP DÉSACTIVÉ »). Armer une bobine, lancer Transient à 10 µs.",
    "<b>Enfoncer le bouton</b> : bandeau rouge « E-STOP OUVERT », toutes les bobines désarmées, plus aucune impulsion à l'oscilloscope.",
    "Bouton enfoncé : armer est refusé (« Cause encore présente »).",
    "Relâcher, toucher le bandeau rouge pour acquitter, réarmer (appui long), relancer : rien ne repart seul.",
    "<b>Débrancher le fil</b> de GPIO%d en marche : même arrêt. Le rebrancher." % PIN,
    "Contact n°2 : bouton enfoncé, plus de lumière dans les fibres même si l'on force une sortie.",
])
heading("Ensuite")
para("Le STOP de la page web (téléphone et PC, touche Échap) reste un confort, pas une sécurité. "
     "Noter les essais réussis, et les refaire après chaque modification du câblage, avant de brancher une bobine.")
c.save()
print("pages :", page_no)
