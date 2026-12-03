"""Genere Plans_de_cablage.pdf (broches lues dans src/Config.h).  pip install reportlab"""
def _version():
    import os, sys
    sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "tools"))
    try:
        import version
        return version.version()
    except Exception:
        return "?"
SIGNATURE = "Thunder Link %s par @CreatyBin" % _version()
import math
import os
import re

from reportlab.lib.colors import HexColor, white
from reportlab.lib.pagesizes import A4
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas
from reportlab.platypus import Paragraph, Table, TableStyle

here = os.path.dirname(os.path.abspath(__file__))
cfg = open(os.path.join(here, "..", "src", "Config.h"), encoding="utf-8").read()


def pin(name):
    return int(re.search(r"PIN_%s\s*=\s*(\d+)" % name, cfg)[1])


OUT = [int(x) for x in re.search(r"PIN_OUTPUTS\[COIL_COUNT\]\s*=\s*\{([^}]*)\}", cfg)[1].split(",")]
P = {n: pin(n) for n in ("NEXTION_RX", "NEXTION_TX", "MIDI_RX", "MIDI_TX", "SD_SCK", "SD_MOSI", "SD_MISO", "SD_CS", "ESTOP")}
ESTOP_ON = re.search(r"#define ESTOP_FITTED (\d)", cfg)[1] == "1"

pdfmetrics.registerFont(TTFont("A", r"C:\Windows\Fonts\arial.ttf"))
pdfmetrics.registerFont(TTFont("B", r"C:\Windows\Fonts\arialbd.ttf"))
pdfmetrics.registerFontFamily("A", normal="A", bold="B", italic="A", boldItalic="B")
W, H = A4
M = 42
INK, GREEN, RED, BLUE, GREY, AMBER = (HexColor(x) for x in ("#1b1e25", "#0b7a43", "#c81e1e", "#1f5fbf", "#6b7280", "#b26a00"))
body = ParagraphStyle("b", fontName="A", fontSize=9.5, leading=13, textColor=INK)
small = ParagraphStyle("s", parent=body, fontSize=8.5, leading=11)
c = canvas.Canvas(os.path.join(here, "Plans_de_cablage.pdf"), pagesize=A4)
c.setTitle("Thunder Link - Plans de câblage")
c.setAuthor("@CreatyBin")
page_no = 0
y = 0


# ------------------------------------------------------------------ mise en page
def new_page(title, sub=""):
    global y, page_no
    if page_no:
        c.showPage()
    page_no += 1
    c.setFillColor(GREEN)
    c.rect(0, H - 6, W, 6, stroke=0, fill=1)
    c.setFont("B", 19)
    c.drawString(M, H - 46, title)
    c.setFont("A", 9)
    c.setFillColor(GREY)
    c.drawString(M, H - 62, sub or "Thunder Link - ESP32 WROOM + Nextion NX8048P070")
    c.drawRightString(W - M, 24, "Plans de câblage  -  page %d  -  " % page_no + SIGNATURE)
    y = H - 82


def para(t, x=M, w=None, style=body, gap=4):
    global y
    p = Paragraph(t, style)
    _, h = p.wrap(w or (W - M - x), 900)
    if y - h < 40:
        print("DEBORDE page", page_no, t[:50])
    p.drawOn(c, x, y - h)
    y -= h + gap


def heading(t):
    global y
    y -= 6
    c.setFillColor(GREEN)
    c.setFont("B", 12)
    c.drawString(M, y - 10, t)
    y -= 18


def table(rows, widths, head=True):
    global y
    data = [[Paragraph(str(x), small) for x in r] for r in rows]
    t = Table(data, colWidths=widths)
    st = [("GRID", (0, 0), (-1, -1), 0.4, HexColor("#c9cdd4")), ("VALIGN", (0, 0), (-1, -1), "MIDDLE"),
          ("TOPPADDING", (0, 0), (-1, -1), 2), ("BOTTOMPADDING", (0, 0), (-1, -1), 2)]
    if head:
        st.append(("BACKGROUND", (0, 0), (-1, 0), HexColor("#e3f3ea")))
    t.setStyle(TableStyle(st))
    _, h = t.wrap(0, 0)
    if y - h < 40:
        print("DEBORDE table page", page_no)
    t.drawOn(c, M, y - h)
    y -= h + 8


def warn(t):
    global y
    p = Paragraph(t, ParagraphStyle("w", parent=body, textColor=RED))
    _, h = p.wrap(W - 2 * M - 16, 900)
    c.setStrokeColor(RED)
    c.setLineWidth(1)
    c.rect(M, y - h - 8, W - 2 * M, h + 10, stroke=1, fill=0)
    p.drawOn(c, M + 8, y - h - 3)
    y -= h + 18


# ------------------------------------------------------------------ symboles
def ink(col=INK, lw=1.1):
    c.setStrokeColor(col)
    c.setFillColor(col)
    c.setLineWidth(lw)


def wire(*pts, col=INK):
    ink(col)
    p = c.beginPath()
    p.moveTo(*pts[0])
    for q in pts[1:]:
        p.lineTo(*q)
    c.drawPath(p, stroke=1, fill=0)


def dot(x, y_):
    ink()
    c.circle(x, y_, 2.2, stroke=0, fill=1)


def text(x, y_, t, size=8, font="A", col=INK, align="l"):
    c.setFont(font, size)
    c.setFillColor(col)
    {"l": c.drawString, "r": c.drawRightString, "c": c.drawCentredString}[align](x, y_, t)


def along(p1, p2, draw, body_len):
    """Dessine un composant de longueur body_len au milieu du segment p1-p2."""
    (x1, y1), (x2, y2) = p1, p2
    L = math.hypot(x2 - x1, y2 - y1)
    a = math.degrees(math.atan2(y2 - y1, x2 - x1))
    c.saveState()
    c.translate(x1, y1)
    c.rotate(a)
    ink()
    s = (L - body_len) / 2
    c.line(0, 0, s, 0)
    c.line(s + body_len, 0, L, 0)
    c.translate(s, 0)
    draw()
    c.restoreState()


def res(p1, p2, label="", side=1):
    along(p1, p2, lambda: c.rect(0, -4, 26, 8, stroke=1, fill=0), 26)
    if label:
        mx, my = (p1[0] + p2[0]) / 2, (p1[1] + p2[1]) / 2
        if p1[1] == p2[1]:
            text(mx, my + 7 * side if side > 0 else my - 13, label, 7.5, align="c")
        else:
            text(mx + 8 * side, my - 3, label, 7.5, align="l" if side > 0 else "r")


def cap(p1, p2, label="", side=1):
    def d():
        c.line(0, 0, 0, 0)
        c.line(0, -7, 0, 7)
        c.line(4, -7, 4, 7)
    along(p1, p2, d, 4)
    if label:
        mx, my = (p1[0] + p2[0]) / 2, (p1[1] + p2[1]) / 2
        text(mx + 10 * side, my - 3, label, 7.5, align="l" if side > 0 else "r")


def diode(p1, p2, label="", led=False, side=1, off=12):
    """Anode en p1, cathode en p2."""
    def d():
        p = c.beginPath()
        p.moveTo(0, -6)
        p.lineTo(0, 6)
        p.lineTo(11, 0)
        p.close()
        c.drawPath(p, stroke=1, fill=1)
        c.line(11, -6, 11, 6)
        if led:
            for k in (0, 5):
                c.line(3 + k, 8, 9 + k, 15)
                c.line(9 + k, 15, 6 + k, 14)
                c.line(9 + k, 15, 8.5 + k, 12)
    along(p1, p2, d, 11)
    if label:
        mx, my = (p1[0] + p2[0]) / 2, (p1[1] + p2[1]) / 2
        text(mx + off * side, my - 3, label, 7.5, align="l" if side > 0 else "r")


def gnd(x, y_):
    wire((x, y_), (x, y_ - 6))
    for k, w in enumerate((8, 5, 2)):
        c.line(x - w, y_ - 6 - 3 * k, x + w, y_ - 6 - 3 * k)


def rail(x, y_, label, col=RED):
    ink(col, 1.4)
    c.line(x - 8, y_, x + 8, y_)
    text(x, y_ + 4, label, 7.5, "B", col, "c")


def npn(x, y_, label=""):
    """Base a (x, y_). Renvoie (collecteur, emetteur)."""
    ink()
    c.circle(x + 16, y_, 13, stroke=1, fill=0)
    c.line(x, y_, x + 10, y_)
    c.setLineWidth(2)
    c.line(x + 10, y_ - 7, x + 10, y_ + 7)
    c.setLineWidth(1.1)
    c.line(x + 10, y_ + 3, x + 20, y_ + 12)
    c.line(x + 10, y_ - 3, x + 20, y_ - 12)
    c.line(x + 20, y_ + 12, x + 20, y_ + 22)
    c.line(x + 20, y_ - 12, x + 20, y_ - 22)
    p = c.beginPath()
    p.moveTo(x + 20, y_ - 12)
    p.lineTo(x + 14, y_ - 11)
    p.lineTo(x + 18, y_ - 6)
    p.close()
    c.drawPath(p, stroke=0, fill=1)
    if label:
        text(x + 32, y_ - 3, label, 7.5)
    return (x + 20, y_ + 22), (x + 20, y_ - 22)


def chip(x, y_, w, h, name, left=(), right=(), col=INK, fill="#f4f6f8", pitch=16):
    """Boitier ; renvoie {nom de broche: (x, y)} des extremites."""
    c.setFillColor(HexColor(fill))
    c.setStrokeColor(col)
    c.setLineWidth(1.3)
    c.roundRect(x, y_ - h, w, h, 4, stroke=1, fill=1)
    text(x + w / 2, y_ - 13, name, 8.5, "B", col, "c")
    pins = {}
    for side, lst in ((0, left), (1, right)):
        for i, n in enumerate(lst):
            if not n:
                continue
            py = y_ - 26 - i * pitch
            ex = x - 14 if side == 0 else x + w + 14
            wire((x if side == 0 else x + w, py), (ex, py))
            text(x + 4 if side == 0 else x + w - 4, py - 3, n, 7, align="l" if side == 0 else "r")
            pins[n] = (ex, py)
    return pins


# ================================================================== page 1
new_page("Plans de câblage", SIGNATURE + " - broches lues dans src/Config.h")
para("Six plans : vue d'ensemble, sorties vers les fibres, écran, MIDI, arrêt d'urgence, carte SD. "
     "Les valeurs sont des valeurs courantes, à adapter à vos composants (surtout les émetteurs optiques). "
     "<b>Tout se câble hors tension, bobines débranchées.</b>")
warn("<b>Règles</b> : signaux de l'ESP32 en <b>3,3 V</b>, jamais de 5 V sur une broche GPIO. "
     "Toutes les masses (GND) sont reliées. GPIO 34 et 35 sont des <b>entrées seules</b>, sans tirage interne. "
     + ("" if ESTOP_ON else "<b>L'arrêt d'urgence physique est actuellement désactivé dans le logiciel</b> (ESTOP_FITTED 0) : "
        "le câbler et le réactiver (page 5) avant de brancher une bobine."))
heading("Vue d'ensemble")
top = y - 4
pins = chip(220, top, 150, 232, "ESP32 WROOM (DevKit)",
            left=["3V3", "GND", "5V / VIN", "GPIO%d" % P["ESTOP"], "GPIO%d" % P["MIDI_RX"], "GPIO%d" % P["MIDI_TX"],
                  "GPIO%d (RX2)" % P["NEXTION_RX"], "GPIO%d (TX2)" % P["NEXTION_TX"], "", "USB"],
            right=["GPIO%d" % g for g in OUT] + ["", "GPIO%d" % P["SD_SCK"], "GPIO%d" % P["SD_MOSI"], "GPIO%d" % P["SD_MISO"], "GPIO%d" % P["SD_CS"]],
            col=GREEN, fill="#eef8f2", pitch=19)
L = [("alim. 3,3 V des montages", RED, 4), ("masse commune", INK, 2), ("alimentation 5 V", RED, 3),
     ("arrêt d'urgence (p. 5)", AMBER, 5), ("entrée MIDI DIN (p. 4)", BLUE, 4), ("sortie MIDI, réservée (p. 4)", GREY, 4),
     ("<- TX écran, fil bleu (p. 3)", BLUE, 3), ("-> RX écran, fil jaune (p. 3)", BLUE, 3), None, ("PC : Thunder Link, flash", GREY, 1)]
for (k, v) in zip(["3V3", "GND", "5V / VIN", "GPIO%d" % P["ESTOP"], "GPIO%d" % P["MIDI_RX"], "GPIO%d" % P["MIDI_TX"],
                   "GPIO%d (RX2)" % P["NEXTION_RX"], "GPIO%d (TX2)" % P["NEXTION_TX"], "", "USB"], L):
    if k and v:
        x0, y0 = pins[k]
        wire((x0, y0), (x0 - 20, y0), col=v[1])
        text(x0 - 24, y0 - 3, v[0], 7.5, col=v[1], align="r")
for i, g in enumerate(OUT):
    x0, y0 = pins["GPIO%d" % g]
    wire((x0, y0), (x0 + 20, y0), col=GREEN)
    text(x0 + 24, y0 - 3, "bobine %d -> émetteur fibre (p. 2)" % (i + 1), 7.5, col=GREEN)
for n, lab in (("SCK", "SCK"), ("MOSI", "MOSI"), ("MISO", "MISO (+10 k vers 3V3)"), ("CS", "CS (+10 k vers 3V3)")):
    x0, y0 = pins["GPIO%d" % P["SD_" + n]]
    wire((x0, y0), (x0 + 20, y0), col=GREY)
    text(x0 + 24, y0 - 3, "SD %s (p. 6)" % lab, 7.5, col=GREY)
y = top - 244
heading("Toutes les liaisons")
rows = [["Fonction", "ESP32", "Vers", "Remarque"]]
rows += [["Bobine %d" % (i + 1), "GPIO%d" % g, "étage de commande -> émetteur fibre", "niveau haut = lumière = impulsion"] for i, g in enumerate(OUT)]
rows += [["Écran RX", "GPIO%d (TX2)" % P["NEXTION_TX"], "Nextion RX (jaune)", "115200 bauds"],
         ["Écran TX", "GPIO%d (RX2)" % P["NEXTION_RX"], "Nextion TX (bleu)", ""],
         ["MIDI entrée", "GPIO%d" % P["MIDI_RX"], "6N138 broche 6", "prise DIN ou câble USB-MIDI"],
         ["MIDI sortie", "GPIO%d" % P["MIDI_TX"], "prise DIN (réservée)", "non utilisée par le logiciel"],
         ["Arrêt d'urgence", "GPIO%d" % P["ESTOP"], "contact NF vers 3V3 + 10 k vers GND", "fermé = marche ; ouvert/coupé = arrêt"],
         ["SD", "GPIO%d/%d/%d/%d" % (P["SD_SCK"], P["SD_MOSI"], P["SD_MISO"], P["SD_CS"]), "SCK / MOSI / MISO / CS", "module 3,3 V"]]
table(rows, [80, 85, 175, 171])

# ================================================================== page 2
new_page("1. Sorties vers les émetteurs fibre", "Une voie par bobine, à répéter 6 fois")
para("L'ESP32 ne peut pas fournir le courant d'un émetteur optique (HFBR-1414, IF-E96...). Chaque sortie commande un "
     "transistor NPN qui allume la LED de l'émetteur. <b>Niveau haut = LED allumée = impulsion.</b> "
     "La résistance de 10 k entre base et masse garde la LED éteinte pendant le démarrage et le flash de l'ESP32, quand la broche flotte.")
top = y - 20
gx = M + 30
rail(gx + 300, top - 4, "+5 V émetteurs")
wire((gx + 300, top - 4), (gx + 300, top - 20))
text(gx + 312, top - 16, "via le 2e contact de l'arrêt d'urgence (p. 5)", 7.5, col=RED)
res((gx + 300, top - 20), (gx + 300, top - 80), "R LED (tableau)", 1)
diode((gx + 300, top - 80), (gx + 300, top - 128), "LED de l'émetteur fibre", led=True, side=1, off=26)
wire((gx + 120, top - 160), (gx + 160, top - 160), col=GREEN)
dot(gx + 120, top - 160)
text(gx + 115, top - 163, "GPIO%d (bobine 1)" % OUT[0], 8, "B", GREEN, "r")
res((gx + 160, top - 160), (gx + 230, top - 160), "1 kΩ", 1)
dot(gx + 245, top - 160)
wire((gx + 230, top - 160), (gx + 280, top - 160))
col_, em = npn(gx + 280, top - 160, "BC337 / 2N2222")
wire(col_, (gx + 300, top - 128))
wire(em, (em[0], top - 205))
gnd(em[0], top - 205)
res((gx + 245, top - 160), (gx + 245, top - 205), "10 kΩ", -1)
gnd(gx + 245, top - 205)
y = top - 230
heading("Valeurs")
table([["Émetteur", "Courant visé", "R LED (alim. 5 V)", "Puissance"],
       ["HFBR-1414 (ST)", "60 mA", "47 Ω", "0,5 W"],
       ["IF-E96 / IF-E91", "30 mA", "100 Ω", "0,25 W"],
       ["Autre", "voir sa fiche", "(5 V - V LED - 0,2 V) / I", "R × I²"]], [130, 90, 160, 131])
heading("Câblage des 6 voies")
table([["Bobine", "ESP32", "Base (1 k + 10 k)", "Émetteur"]] +
      [["%d" % (i + 1), "GPIO%d" % g, "transistor %d" % (i + 1), "fibre vers le récepteur de la bobine %d" % (i + 1)] for i, g in enumerate(OUT)],
      [60, 90, 150, 211])
para("<b>Contrôle avant toute bobine</b> : oscilloscope sur le collecteur de chaque transistor, page TRANSIENT, ontime 10 µs. "
     "On doit voir des impulsions de la bonne largeur sur la bonne voie, et rien à la mise sous tension ni pendant un flash.")
para("Si votre récepteur fonctionne « lumière = arrêt » (inversé), ne pas inverser le câblage : adapter le logiciel (niveau de repos des sorties, src/hal/RMTOut).", style=small)

# ================================================================== page 3
new_page("2. Écran Nextion et alimentation", "NX8048P070_011R (7 pouces), nappe 4 fils fournie avec l'écran")
top = y - 10
e = chip(M + 10, top, 130, 110, "ESP32", right=["5V / VIN", "GND", "GPIO%d (TX2)" % P["NEXTION_TX"], "GPIO%d (RX2)" % P["NEXTION_RX"]], col=GREEN, fill="#eef8f2", pitch=20)
n = chip(M + 330, top, 130, 110, "Nextion 7\"", left=["+5V (rouge)", "GND (noir)", "RX (jaune)", "TX (bleu)"], col=BLUE, fill="#eef3fb", pitch=20)
for a, b_, col_ in (("5V / VIN", "+5V (rouge)", RED), ("GND", "GND (noir)", INK)):
    wire(e[a], n[b_], col=col_)
mx = (e["GPIO%d (TX2)" % P["NEXTION_TX"]][0] + n["RX (jaune)"][0]) / 2
wire(e["GPIO%d (TX2)" % P["NEXTION_TX"]], n["RX (jaune)"], col=AMBER)
ex, ey = e["GPIO%d (RX2)" % P["NEXTION_RX"]]
nx_, ny = n["TX (bleu)"]
wire((ex, ey), (nx_, ny), col=BLUE)
text(mx, e["GPIO%d (TX2)" % P["NEXTION_TX"]][1] + 3, "TX -> RX", 7.5, col=AMBER, align="c")
text(mx, ey + 3, "RX <- TX", 7.5, col=BLUE, align="c")
# alimentation : piquage sur les fils 5 V et GND, entre les deux boitiers
x5, x0 = mx + 50, mx + 80
v5, v0 = e["5V / VIN"][1], e["GND"][1]
ps = chip(M + 150, top - 150, 120, 60, "Alim. 5 V 2 A", right=["+5 V", "0 V"], col=RED, fill="#fdeeee", pitch=18)
wire(ps["+5 V"], (x5, ps["+5 V"][1]), (x5, v5), col=RED)
wire(ps["0 V"], (x0, ps["0 V"][1]), (x0, v0))
dot(x5, v5)
dot(x0, v0)
cy = ps["0 V"][1] - 30
wire((x5, ps["+5 V"][1]), (x5, cy), col=RED)
wire((x0, ps["0 V"][1]), (x0, cy))
dot(x5, ps["+5 V"][1])
dot(x0, ps["0 V"][1])
cap((x5, cy), (x0, cy))
text(x0 + 10, cy - 3, "470 µF (+ côté 5 V)", 7.5)
y = top - 260
para("- Les fils <b>se croisent</b> : TX de l'un vers RX de l'autre. Inversés, rien ne casse mais l'écran reste muet.<br/>"
     "- L'écran 7\" consomme trop pour l'USB : <b>alimentation 5 V séparée</b> (2 A), pas la broche 5 V de l'ESP32 alimentée par l'USB du PC.<br/>"
     "- Cette alimentation peut aussi alimenter l'ESP32 par sa broche 5V/VIN. Le câble USB peut rester branché en même temps "
     "(la carte a une diode), pour Thunder Link et les mises à jour.<br/>"
     "- Les sorties de l'écran sont en 3,3 V, ses entrées acceptent 3,3 V : <b>pas d'adaptateur de niveau</b>.<br/>"
     "- Si l'écran est débranché ou muet plus de 0,75 s, le logiciel coupe tout (« ÉCRAN PERDU »).")

# ================================================================== page 4
new_page("3. MIDI : prise DIN", "Entrée active ; sortie câblable mais pas encore gérée par le logiciel")
para("L'entrée MIDI est isolée par un optocoupleur <b>6N138</b> (norme MIDI). Une prise DIN 5 broches femelle suffit ; un "
     "<b>câble USB-MIDI</b> du commerce branché dessus (sa fiche « OUT ») fait de l'interrupteur une interface MIDI reconnue sans pilote.")
top = y - 30
din = chip(M, top, 90, 96, "DIN entrée", right=["4", "5", "2 (non relié)"], col=BLUE, fill="#eef3fb", pitch=20)
oc = chip(M + 250, top, 110, 96, "6N138", left=["2 anode", "3 cathode", "", "5 GND"], right=["8 VCC", "6 sortie", "7"], col=INK, pitch=20)
res(din["4"], (M + 175, din["4"][1]), "220 Ω", 1)
wire((M + 175, din["4"][1]), oc["2 anode"])
wire(din["5"], (M + 140, din["5"][1]), (M + 140, oc["3 cathode"][1]), oc["3 cathode"])
dot(M + 205, oc["2 anode"][1])
dot(M + 205, oc["3 cathode"][1])
diode((M + 205, oc["3 cathode"][1]), (M + 205, oc["2 anode"][1]), "1N4148", side=-1)
gnd(*oc["5 GND"])
vx = oc["8 VCC"][0] + 10
rail(vx + 60, top + 14, "3V3")
wire((vx + 60, top + 14), (vx + 60, oc["8 VCC"][1]), oc["8 VCC"], col=RED)
res((vx + 60, oc["8 VCC"][1]), (vx + 60, oc["6 sortie"][1]), "1 kΩ", 1)
dot(vx + 60, oc["8 VCC"][1])
dot(vx + 60, oc["6 sortie"][1])
wire(oc["6 sortie"], (vx + 95, oc["6 sortie"][1]), col=BLUE)
text(vx + 99, oc["6 sortie"][1] - 3, "GPIO%d" % P["MIDI_RX"], 8.5, "B", BLUE)
res((oc["7"][0], oc["7"][1]), (oc["7"][0], oc["7"][1] - 60), "4,7 kΩ", 1)
gnd(oc["7"][0], oc["7"][1] - 60)
text(M + 130, top - 128, "100 nF entre les broches 8 et 5, au plus près du 6N138", 7, col=GREY)
y = top - 150
heading("Sortie MIDI (prévue, pas encore gérée)")
top = y - 14
dout = chip(M + 330, top, 90, 74, "DIN sortie", left=["4", "5", "2"], col=GREY, fill="#f4f4f4", pitch=20)
rail(M + 100, top - 2, "3V3")
wire((M + 100, top - 2), (M + 100, dout["4"][1]))
res((M + 100, dout["4"][1]), dout["4"], "33 Ω", 1)
text(M + 60, dout["5"][1] - 3, "GPIO%d" % P["MIDI_TX"], 8.5, "B", GREY, "r")
res((M + 66, dout["5"][1]), dout["5"], "10 Ω", -1)
wire(dout["2"], (M + 150, dout["2"][1]), (M + 150, dout["2"][1] - 8))
gnd(M + 150, dout["2"][1] - 8)
y = top - 100
para("Valeurs de la norme MIDI pour une alimentation 3,3 V. <b>Brochage DIN</b> : numéros moulés sur la prise ; vue côté soudures, "
     "l'ordre est inversé gauche-droite. Si l'entrée ne reçoit rien (compteur DIN à 0 sur la page MIDI), inverser d'abord les fils 4 et 5.")

# ================================================================== page 5
new_page("4. Arrêt d'urgence", "Contact normalement fermé : un fil coupé arrête aussi")
para("Bouton « coup de poing » à <b>deux contacts NF</b>. Le premier informe l'ESP32 ; le second coupe "
     "<b>matériellement</b> l'alimentation des émetteurs fibre, même si le logiciel est bloqué.")
top = y - 30
rail(M + 60, top, "3V3")
wire((M + 60, top), (M + 60, top - 20))


def nc(x, y_, label):
    ink()
    c.circle(x, y_, 2.5, stroke=1, fill=0)
    c.circle(x, y_ - 30, 2.5, stroke=1, fill=0)
    c.line(x - 6, y_ - 3, x - 6, y_ - 27)
    c.line(x - 6, y_ - 3, x, y_ - 3)
    c.line(x - 6, y_ - 27, x, y_ - 27)
    c.setDash(2, 2)
    c.line(x - 6, y_ - 15, x - 22, y_ - 15)
    c.setDash()
    text(x + 8, y_ - 18, label, 7.5)


nc(M + 60, top - 20, "contact NF 1")
wire((M + 60, top - 52), (M + 60, top - 70))
res((M + 60, top - 70), (M + 140, top - 70), "1 kΩ", 1)
dot(M + 160, top - 70)
wire((M + 140, top - 70), (M + 210, top - 70), col=AMBER)
text(M + 214, top - 73, "GPIO%d" % P["ESTOP"], 8.5, "B", AMBER)
res((M + 160, top - 70), (M + 160, top - 130), "10 kΩ", -1)
gnd(M + 160, top - 130)
cap((M + 185, top - 70), (M + 185, top - 130), "100 nF", 1)
wire((M + 160, top - 70), (M + 185, top - 70))
gnd(M + 185, top - 130)
# second contact
rail(M + 350, top, "+5 V alim.")
wire((M + 350, top), (M + 350, top - 20), col=RED)
nc(M + 350, top - 20, "contact NF 2")
wire((M + 350, top - 52), (M + 350, top - 80), col=RED)
text(M + 358, top - 78, "+5 V émetteurs (R LED, page 2)", 7.5, col=RED)
y = top - 160
para("- Fermé : GPIO%d à 3,3 V = marche. Ouvert, fil coupé ou débranché : la résistance de 10 k tire à 0 = <b>arrêt, tout désarmé</b>. "
     "Le 1 kΩ et le 100 nF filtrent les parasites des bobines." % P["ESTOP"])
para("- Après un arrêt : refermer le bouton, acquitter sur l'écran, puis réarmer chaque bobine (appui long). Rien ne repart seul.")
warn("<b>Activation dans le logiciel</b> : mettre <b>#define ESTOP_FITTED 1</b> dans src/Config.h, compiler et flasher. "
     "Tant qu'il vaut 0, l'arrêt d'urgence est ignoré (bandeau d'avertissement à l'écran)."
     + (" État actuel : <b>désactivé</b>." if not ESTOP_ON else " État actuel : activé."))

# ================================================================== page 6
new_page("5. Module carte microSD", "Lecteur de fichiers MIDI : voir le guide de l'interface")
top = y - 40
sd = chip(M + 330, top - 20, 120, 140, "Module microSD 3,3 V", left=["VCC", "GND", "SCK", "MOSI", "MISO", "CS"], col=GREY, fill="#f4f4f4", pitch=18)
for n_, lab, col_ in (("SCK", "GPIO%d" % P["SD_SCK"], INK), ("MOSI", "GPIO%d" % P["SD_MOSI"], INK), ("MISO", "GPIO%d" % P["SD_MISO"], INK), ("CS", "GPIO%d" % P["SD_CS"], INK)):
    wire((M + 60, sd[n_][1]), sd[n_], col=col_)
    text(M + 56, sd[n_][1] - 3, lab, 8.5, "B", align="r")
wire((M + 200, top + 20), (M + 200, sd["VCC"][1]), sd["VCC"], col=RED)
rail(M + 200, top + 20, "3V3")
wire(sd["GND"], (M + 230, sd["GND"][1]), (M + 230, sd["GND"][1] - 8))
gnd(M + 230, sd["GND"][1] - 8)
for n_, x_ in (("MISO", M + 130), ("CS", M + 160)):
    dot(x_, sd[n_][1])
    res((x_, top + 20), (x_, sd[n_][1] + 70), "10 kΩ", -1 if n_ == "MISO" else 1)
    wire((x_, sd[n_][1] + 70), (x_, sd[n_][1]))
    wire((x_, top + 20), (M + 200, top + 20), col=RED)
y = top - 170
para("- GPIO%d n'a pas de tirage interne : la 10 k vers 3V3 sur MISO est <b>obligatoire</b>. Celle de CS garde la carte muette au démarrage." % P["SD_MISO"])
para("- Module « 5 V » à régulateur : VCC sur 5 V, vérifier au multimètre que MISO sort bien en 3,3 V.")
para("- Fils de moins de 15 cm, condensateurs 100 nF + 10 µF entre VCC et GND du module. Carte de 32 Go au plus, en FAT32.")
para("- Détails pas à pas : <b>Guide_module_SD.pdf</b>, dans ce même dossier.")
c.save()
print("pages :", page_no)
