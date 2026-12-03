"""Genere Guide_interface.pdf.   pip install reportlab pillow
   UI_DUMP=ui.txt python ../test/run_tests.py
   python ../test/apercu.py ui.txt pages.png dossier
   python make_guide.py dossier"""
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
import sys
from reportlab.lib.pagesizes import A4
from reportlab.lib.colors import HexColor, white
from reportlab.lib.styles import ParagraphStyle
from reportlab.pdfbase import pdfmetrics
from reportlab.pdfbase.ttfonts import TTFont
from reportlab.pdfgen import canvas
from reportlab.platypus import Paragraph

IMG = sys.argv[1]
here = os.path.dirname(os.path.abspath(__file__))
import re as _re
_ESTOP = _re.search(r"#define ESTOP_FITTED (\d)", open(os.path.join(here, "..", "src", "Config.h"), encoding="utf-8").read())[1] == "1"
pdfmetrics.registerFont(TTFont("A", r"C:\Windows\Fonts\arial.ttf"))
pdfmetrics.registerFont(TTFont("B", r"C:\Windows\Fonts\arialbd.ttf"))
pdfmetrics.registerFontFamily("A", normal="A", bold="B", italic="A", boldItalic="B")
W, H = A4
M = 42
INK, GREY, ACC, RED, ORANGE = map(HexColor, ("#1b1e25", "#5b6170", "#5a4be0", "#c92a2f", "#b45309"))
body = ParagraphStyle("b", fontName="A", fontSize=10, leading=13.6, textColor=INK)
small = ParagraphStyle("s", parent=body, fontSize=9, leading=12, textColor=GREY)
c = canvas.Canvas(os.path.join(here, "Guide_interface.pdf"), pagesize=A4)
c.setTitle("Thunder Link - Guide de l'interface")
num = [0]
y = 0


BOTTOM = 46      # au-dessous : pied de page
title_now = [""]


def room(h):
    """Pas la place pour h points : suite sur une nouvelle page (plus rien n'est ecrit hors de la page)."""
    if y - h < BOTTOM:
        page(title_now[0] + " (suite)", keep=True)


def para(text, x=M, w=W - 2 * M, style=body, gap=6):
    global y
    p = Paragraph(text, style)
    _, h = p.wrap(w, 1000)
    room(h)
    p.drawOn(c, x, y - h)
    y -= h + gap


def page(title, sub="", keep=False):
    global y
    if num[0]:
        c.showPage()
    num[0] += 1
    if not keep:
        title_now[0] = title
    c.setFillColor(ACC)
    c.setFont("B", 21)
    c.drawString(M, H - 58, title)
    y = H - 70
    if sub:
        para(sub, style=small, gap=8)
    c.setFillColor(GREY)
    c.setFont("A", 8)
    c.drawString(M, 26, SIGNATURE + ("" if _ESTOP else " - version d'essai, sans bobine"))
    c.drawRightString(W - M, 26, "%d" % num[0])


def shot(name, marks=(), w=W - 2 * M):
    """Capture + reperes (n, x, y) en coordonnees de l'ecran 800x480."""
    global y
    s = w / 800
    h = 480 * s
    room(h)
    x0 = M + (W - 2 * M - w) / 2
    c.drawImage(os.path.join(IMG, name + ".png"), x0, y - h, w, h)
    for n, mx, my in marks:
        cx, cy = x0 + mx * s, y - my * s
        c.setFillColor(HexColor("#ffd43b"))
        c.setStrokeColor(INK)
        c.circle(cx, cy, 8.2, stroke=1, fill=1)
        c.setFillColor(INK)
        c.setFont("B", 9.5)
        c.drawCentredString(cx, cy - 3.3, str(n))
    y -= h + 14


def items(rows):
    global y
    for n, text in rows:
        # Mesurer d'abord : la pastille doit rester sur la meme page que son texte.
        room(Paragraph(text, body).wrap(W - 2 * M - 24, 1000)[1])
        top = y
        para(text, x=M + 24, w=W - 2 * M - 24, gap=5)
        c.setFillColor(HexColor("#ffd43b"))
        c.setStrokeColor(INK)
        c.circle(M + 9, top - 7.5, 8.2, stroke=1, fill=1)
        c.setFillColor(INK)
        c.setFont("B", 9.5)
        c.drawCentredString(M + 9, top - 10.8, str(n))


def h2(text, col=INK):
    global y
    room(60)  # pas de titre seul en bas de page
    y -= 4
    c.setFillColor(col)
    c.setFont("B", 12.5)
    c.drawString(M, y - 11, text)
    y -= 20


def table(head, rows, widths):
    global y
    for k, row in enumerate([head] + rows):
        ps = [Paragraph(("<b>%s</b>" if k == 0 else "%s") % t, ParagraphStyle("t", parent=body, fontSize=9.3, leading=12)) for t in row]
        hs = [p.wrap(w - 10, 500)[1] for p, w in zip(ps, widths)]
        h = max(hs) + 8
        room(h)
        if k == 0:
            c.setFillColor(HexColor("#e9e7fb"))
            c.rect(M, y - h, sum(widths), h, stroke=0, fill=1)
        x = M
        for p, w, ph in zip(ps, widths, hs):
            p.drawOn(c, x + 5, y - 4 - ph)
            x += w
        c.setStrokeColor(HexColor("#c9ccd6"))
        c.line(M, y - h, M + sum(widths), y - h)
        y -= h
    y -= 10


# ------------------------------------------------------------------ 1
page("Guide de l'interface", "Thunder Link pour ESP32 et écran Nextion NX8048P070 (7 pouces). Les images sont dessinées à partir des commandes envoyées à l'écran ; les polices réelles diffèrent un peu.")
h2("À lire d'abord", RED)
para(("" if _ESTOP else "<b>Cette version sert aux essais, bobines débranchées.</b> L'E-stop physique y est désactivé : l'écran le rappelle en haut (« E-STOP DÉSACTIVÉ »). ")
     + "<b>Lecteur sur carte microSD : pas encore fait</b> (le lecteur joue la mémoire interne). "
     "<b>Pas encore essayés sur une vraie carte</b> : page web en mode PC fixe / box, mesures à l'oscilloscope, bouton coup de poing. "
     "Ne jamais brancher une bobine sans l'arrêt d'urgence physique câblé, activé et essayé.")
h2("Le principe en 4 étapes")
items([
    (1, "<b>Choisir le profil</b> de chaque bobine (page Bobines). Il fixe ses limites."),
    (2, "<b>Armer</b> une ou plusieurs bobines : maintenir leur numéro 0,8 seconde."),
    (3, "<b>Régler</b> l'ontime et la fréquence (page Transient). L'ontime vaut 0 à l'allumage."),
    (4, "<b>Lancer</b>. Seules les bobines armées reçoivent des impulsions, montées progressivement."),
])
h2("Où se trouve quoi")
table(["Page", "À quoi elle sert", "On y accède par"], [
    ["Accueil", "Tuiles, état, arrêt d'urgence, armement", "Allumage, flèche"],
    ["Transient", "Ontime, fréquence, salves, par bobine", "Accueil"],
    ["MIDI", "Ontime des notes, canaux, enveloppes", "Accueil"],
    ["Lecteur", "Fichiers MIDI, playlist, boucle, aléatoire", "Accueil, page MIDI"],
    ["Morceau", "Canaux, pistes d'un titre", "Appui long sur un titre"],
    ["Paramètres", "Bobines, Profils, Wi-Fi, Couleurs", "Accueil"],
    ["Bobines", "Nom, profil et limites de chaque sortie", "Paramètres"],
    ["Profils / Profil", "Bibliothèque de profils, fiche d'un profil", "Paramètres"],
    ["Saisie", "Clavier pour un nom ou un nombre", "Toucher un nom ou une valeur"],
], [90, 260, 161])
h2("Présent sur toutes les pages")
table(["Zone", "Fonction"], [
    ["Arrêt d'urgence", "Le bouton coup de poing (GPIO34, Guide_arret_urgence.pdf) et le STOP de la page web (téléphone, PC : Échap). Plus de bouton STOP à l'écran."],
    ["Flèche (en haut à gauche)", "Retour à la page précédente ; sur le clavier : annuler."],
    ["Message (en haut)", "État ou alerte. Rouge : le toucher pour acquitter. Bandeau jaune bref : réponse à votre dernier appui."],
    ["Barre du bas", "Bobines armées ; titre en lecture ; signature et version (1.8.n : n = numéro de construction) ; à droite, le mode (TRANSIENT ou MIDI) s'allume quand il est lancé."],
    ["Couleurs", "Au choix (Paramètres > Couleurs). Les états des bobines ne changent jamais : vert armée, rouge désarmée, violet elle joue."],
], [150, 361])

# ------------------------------------------------------------------ photos
PHOTOS = os.path.join(here, "photos")


def photo(name, x, top, w, caption):
    """Photo de docs/photos reduite en memoire (le PDF reste leger), legende dessous. Renvoie le bas."""
    from PIL import Image, ImageOps
    from reportlab.lib.utils import ImageReader
    im = ImageOps.exif_transpose(Image.open(os.path.join(PHOTOS, name))).convert("RGB")
    im.thumbnail((1200, 1200))
    buf = io.BytesIO()
    im.save(buf, "JPEG", quality=82)
    buf.seek(0)
    h = w * im.height / im.width
    c.drawImage(ImageReader(buf), x, top - h, w, h)
    p = Paragraph(caption, small)
    _, ph = p.wrap(w, 200)
    p.drawOn(c, x, top - h - 4 - ph)
    return top - h - 4 - ph


import io  # noqa: E402
if all(os.path.exists(os.path.join(PHOTOS, n)) for n in ("3574.jpg", "3579.jpg", "3575.jpg")):
    page("Le boîtier", "Le prototype en essai, bobines débranchées : version 1.8.164, 4 bobines en service. Sur ces photos, "
         "l'arrêt d'urgence physique n'était pas encore câblé (« E-STOP DÉSACTIVÉ » en haut de l'écran).")
    pw, gap = 205, 18
    x1 = M + (W - 2 * M - 2 * pw - gap) / 2
    b1 = photo("3574.jpg", x1, y, pw, "Accueil : six tuiles, les bobines en bas (vert armée, rouge désarmée).")
    b2 = photo("3579.jpg", x1 + pw + gap, y, pw, "Boîtier ouvert, tableau MIDI PRO pendant une lecture.")
    y = min(b1, b2) - 14
    lw = 430
    y = photo("3575.jpg", M + (W - 2 * M - lw) / 2, y, lw,
              "Tableau MIDI PRO sur le vrai écran : fiches des bobines, faders ONTIME, AMOUNT, ATTACK, DECAY, SUSTAIN, RELEASE, "
              "interrupteurs LIVE / PRESET et TOUTES / INDIVIDUEL. Les couleurs et les polices réelles diffèrent un peu des captures "
              "de ce guide, dessinées par la simulation.") - 8
    if y < 46:
        print("DEBORDE page", num[0], "photos")

# ------------------------------------------------------------------ 2
page("Accueil")
shot("menu", [(1, 60, 80), (2, 320, 80), (3, 580, 80), (4, 60, 222), (5, 320, 222), (6, 580, 222), (7, 22, 360), (8, 22, 418), (9, 358, 34), (10, 262, 463)])
items([
    (1, "<b>Transient</b> : réglage des impulsions."),
    (2, "<b>MIDI</b> : jouer des notes."),
    (3, "<b>Lecteur</b> : fichiers MIDI (mémoire et carte SD)."),
    (4, "<b>Paramètres</b> : <b>Bobines</b> (limites de chaque sortie), <b>Profils</b> et <b>Wi-Fi</b>."),
    (5, "<b>État</b> : mode et marche en haut ; jauge <b>charge</b> (duty de la bobine la plus chargée par rapport à sa limite) et jauge <b>armées</b> (bobines armées sur 6), de part et d'autre du bouton rond. <b>Toucher la tuile</b> démarre (vert) ou arrête (jaune) les impulsions du mode affiché, sans désarmer. Après un arrêt : acquitter d'abord (message en haut)."),
    (6, "<b>Arrêt d'urgence</b> (rouge) : coupe tout et désarme toutes les bobines, comme le STOP de la page web ; relancer exige l'acquit (message en haut) puis un nouvel armement. En attendant le bouton coup de poing physique."),
    (7, "<b>Bobine 1 à 6.</b> Contour rouge : désarmée. Vert plein : armée. <b>Violet : elle joue</b>, en direct. <b>Maintenir 0,8 s</b> pour armer (une barre jaune se remplit) ; <b>un simple appui</b> désarme aussitôt. Si le doigt quitte le bouton, rien n'est armé."),
    (8, "<b>Sous chaque bobine</b> : barre = duty réel par rapport à sa limite (jaune au-delà de 90 %) ; puis les <b>notes jouées</b>, ou « désarmée »."),
    (9, "<b>Message d'état.</b> Liste complète en dernière page."),
    (10, "<b>Barre d'état</b> : bobines armées, signature et version, mode en marche."),
])

page("Paramètres")
shot("reglages", [(1, 60, 92), (2, 320, 92), (3, 580, 92), (4, 60, 224), (5, 20, 368)])
items([
    (1, "<b>Bobines</b> : nom, profil et limites de chaque sortie."),
    (2, "<b>Profils</b> : bibliothèque de profils (créer, dupliquer, supprimer)."),
    (3, "<b>Wi-Fi</b> : téléphone (point d'accès THUNDER-LINK) ou PC fixe (box)."),
    (4, "<b>Couleurs</b> : palette de l'écran."),
    (5, "<b>Tableau MIDI</b> : SIMPLE (curseur d'ontime, grandes fiches) ou PRO (faders ontime et enveloppe live, fiches basses, boutons sur la ligne du triangle). Gardé (enregistré seul, bobines désarmées)."),
])
para("La flèche ramène à l'accueil ; depuis Bobines, Profils, Wi-Fi ou Couleurs, elle ramène ici.")
h2("Couleurs")
shot("couleurs", [(1, 20, 74)], w=380)
items([
    (1, "<b>Six palettes</b> : RADIOACTIF, AMBRE, ACIER, SYNTHWAVE, CONTRASTE, PHOSPHORE, chacune dessinée dans ses couleurs. Toucher : tout l'écran change aussitôt ; la palette est gardée (enregistrée seule, bobines désarmées)."),
])

# ------------------------------------------------------------------ 3
page("Transient")
shot("marche", [(1, 16, 72), (2, 16, 124), (3, 16, 176), (4, 16, 228), (5, 446, 70), (6, 600, 84), (7, 16, 282), (8, 16, 304), (9, 548, 392), (10, 18, 10), (11, 222, 392)])
items([
    (1, "<b>Ontime</b> : durée de chaque impulsion, jusqu'au maximum du profil de la cible. Sur TOUTES, chaque bobine s'arrête à <b>sa</b> limite."),
    (2, "<b>Fréquence</b> : 1 à 1000 Hz. Échelle progressive, plus précise dans les graves."),
    (3, "<b>Cycles</b> : impulsions par salve, 1 à 250. <b>0 = continu</b>, sans salves."),
    (4, "<b>Pause</b> : silence entre deux salves, 0 à 1000 ms. Sans effet en continu."),
    (5, "<b>- et +</b> : un cran (1 µs, 1 Hz, 1 cycle, 10 ms). <b>Maintenu</b> : répète 10 fois par seconde, puis de 10 en 10 après 1,5 s."),
    (6, "<b>Curseur</b> : toucher ou glisser. S'arrêter un instant avant de lever le doigt."),
    (7, "<b>Duty demandé</b> (ontime x fréquence) de la bobine la plus chargée ou de la cible, et sa limite. En <b>jaune</b>, la demande dépasse : l'ontime réel est réduit automatiquement."),
    (8, "<b>Bobines</b> : <b>appui court = la régler</b> (cadre jaune ; à nouveau = toutes), <b>appui long = armer</b> (0,8 s) ou désarmer (0,4 s). Dessous, l'ontime que <b>cette bobine jouera vraiment</b> ; en jaune si son profil le réduit."),
    (9, "<b>Lancer / Arrêter.</b> Triangle vert : lancer ; barres jaunes : en marche."),
    (10, "<b>Flèche</b> : retour à l'accueil. Les impulsions continuent si c'est lancé."),
    (11, "<b>Cible</b> : ce que règlent les curseurs (numéro et nom de la bobine, ou TOUTES). Toucher pour revenir à TOUTES. Chaque bobine garde ses propres réglages."),
])

# ------------------------------------------------------------------ MIDI
page("MIDI")
shot("notes", [(1, 16, 72), (2, 40, 114), (3, 16, 206), (4, 16, 158), (10, 350, 158), (5, 682, 158), (9, 16, 232), (8, 548, 392)], w=430)
items([
    (1, "<b>Ontime en %</b> du maximum de <b>chaque</b> bobine (à pleine vélocité) : à 50 %, une bobine de 1000 µs joue 500 µs et une de 50 µs joue 25 µs. 0 % à l'allumage."),
    (2, "<b>Curseur</b> de l'ontime : toucher ou glisser."),
    (3, "<b>Octets reçus</b> par USB et DIN, notes en cours. À droite, <b>pourquoi rien ne joue</b> : aucun MIDI, pas lancé, pas armé, ontime à 0, notes coupées."),
    (4, "<b>Canaux</b> : quel canal joue sur quelle bobine."),
    (10, "<b>Lecteur</b> de fichiers MIDI (et retour par son bouton MIDI)."),
    (5, "<b>ENVELOPPES</b> : la liste des enveloppes et le choix de l'instrument (AUTO suit le morceau ; UTILISER sur une enveloppe système : la même pour toutes les notes)."),
    (9, "<b>Fiche de chaque bobine</b>, toute la fiche se touche (appui long : armer ; appui court : désarmer). En haut : numéro, <b>vert armée</b>, <b>rouge désarmée</b> (pleine si une note lui arrive), <b>violet avec une jauge</b> quand elle joue (duty réel / sa limite, échelle vert-jaune-orange-rouge). Au milieu : les notes reçues. En bas : son ontime (µs) et la <b>fréquence jouée</b> (note la plus récente, pitch bend compris), ou « DÉSARMÉE »."),
    (8, "<b>Triangle vert</b> : lancer ; <b>barres jaunes</b> : en marche, toucher pour arrêter. Le MIDI et le Transient s'excluent."),
])
room(300)  # titre et capture sur la meme page
h2("Tableau MIDI PRO")
shot("midi_pro", [(1, 16, 92), (7, 150, 10), (9, 640, 60), (2, 16, 180), (3, 130, 180), (4, 16, 342), (6, 342, 342), (5, 16, 394)], w=430)
items([
    (1, "<b>Fiches des bobines</b>, plus basses : mêmes informations. En TOUTES : appui long = armer, appui court = désarmer. En INDIVIDUEL : appui court = <b>choisir la bobine</b> réglée par les faders (cadre ambre), appui long = armer ou désarmer."),
    (7, "<b>Forme de l'enveloppe</b> de la bobine réglée (orange : réglage live) ; sa hauteur suit l'ontime, à titre indicatif."),
    (9, "Sous l'état général : <b>pourquoi rien ne joue</b> (aucun MIDI, pas lancé, pas armé, ontime à 0, notes coupées)."),
    (2, "<b>ONTIME</b> : fader, la valeur suit le doigt (haut = plus). En TOUTES : toutes les bobines ; en INDIVIDUEL : la bobine choisie seule. Doigt posé : la valeur s'affiche à la place du nom."),
    (3, "<b>Enveloppe</b> : Amount, Attack, Decay, Sustain, Release, tout de suite, même sur les notes qui sonnent."),
    (4, "<b>LIVE / PRESET</b> (interrupteur à levier) : LIVE = les réglages des faders ; PRESET = les enveloppes enregistrées (PERSO de chaque bobine, sinon système). Passer en PRESET efface les réglages live ; de retour en LIVE, les faders partent des presets. Toucher un fader en PRESET repasse en LIVE. La notification en haut donne le nom du preset (PERSO n, enveloppe système ou AUTO)."),
    (6, "<b>TOUTES / INDIVIDUEL</b> (interrupteur à levier) : TOUTES = un fader change son paramètre sur chaque bobine ; INDIVIDUEL = une seule bobine (son nom s'affiche), choisie en touchant sa fiche."),
    (5, "<b>CANAUX, LECTEUR, ENVELOPPES</b> sur la ligne du triangle."),
])
para("Le réglage live n'est pas enregistré : effacé à l'allumage.")
para("<b>Enregistrement automatique</b> des canaux, enveloppes et instrument : 1,5 s après le dernier changement, "
     "dès que toutes les bobines sont désarmées. L'ontime (%) n'est pas gardé : 0 % à chaque allumage.")
para("<b>Branchement USB</b> : 115200 bauds, avec <b>ThunderLink.exe</b> (dossier pont) : sortie MIDI « Thunder Link », sans redémarrer la carte. "
     "<b>Reconnus</b> : notes, vélocité, pitch bend (plage réglable), modulation, volume, expression, pédale, programmes, coupures. "
     "Une note sans fin s'éteint seule après 20 s. Si la limite de duty est atteinte, toutes les notes sont réduites ensemble.")

page("Canaux et enveloppes")
shot("canaux", [(1, 66, 106), (2, 640, 74), (3, 20, 120)], w=350)
items([
    (1, "<b>Case verte</b> : ce canal joue sur cette bobine. <b>Jaune</b> : coché ici, mais refusé par le profil de la bobine. Toucher pour changer ; effet immédiat."),
    (2, "<b>Numéro de canal</b> : toute la colonne."),
    (3, "<b>B1 à B6</b> : toute la ligne. <b>Réinitialiser</b> (en bas, deux appuis) : tout recocher."),
])
shot("enveloppes", [(4, 20, 76), (5, 640, 394)], w=350)
items([
    (4, "<b>À gauche, les six enveloppes système</b> (lecture seule) ; <b>à droite, les PERSO</b> (6 au plus), avec le nom des bobines qui les utilisent. Toucher pour ouvrir la fiche."),
    (5, "<b>Défauts</b> : remet les six enveloppes système (deux appuis). <b>NOUVELLE ENVELOPPE</b> (en bas à gauche) : en créer une. <b>AUTO</b> : l'instrument suit le morceau ; sur une fiche système, <b>UTILISER</b> impose cette enveloppe à toutes les notes (marquée EN SERVICE)."),
])

page("Nouvelle enveloppe")
shot("nouvelle_enveloppe", [(1, 20, 72), (2, 640, 76), (3, 40, 206), (4, 60, 352), (5, 20, 396)], w=430)
items([
    (1, "<b>Forme du signal</b> : niveau joué pendant une note type. Pointillé : la touche est relâchée."),
    (2, "<b>ENREGISTRER</b> : l'enveloppe entre dans la liste (PERSO n) et devient l'enveloppe par défaut des bobines cochées."),
    (3, "<b>Faders</b> : la valeur suit le doigt (haut = plus). <b>Amount</b> : 0 % = note neutre (pleine, coupée au relâchement), 100 % = enveloppe entière. <b>Attack</b> 0-5 s, <b>Decay</b> 0-10 s, <b>Sustain</b> 0-100 %, <b>Release</b> 0-5 s. Départ : l'enveloppe en service."),
    (4, "<b>Valeur</b> : la toucher pour la taper au clavier."),
    (5, "<b>Bobines</b> (facultatif) : cochées, elles jouent la nouvelle enveloppe <b>en direct</b> pour l'écouter, et la reçoivent à l'enregistrement. Retour sans enregistrer : elles reprennent la leur."),
])
shot("enveloppe_perso", [(1, 640, 76), (2, 20, 396)], w=430)
items([
    (1, "<b>SUPPRIMER</b> (deux appuis) : retire la PERSO ; ses bobines reprennent l'enveloppe système."),
    (2, "<b>Bobines</b> : allumées = elles utilisent cette PERSO. Toucher pour ajouter ou retirer une bobine."),
])
para("Les enveloppes système ne changent jamais. L'enregistrement se fait seul, bobines désarmées.")

page("Wi-Fi et page web")
shot("wifi", [(1, 212, 78), (2, 212, 136), (3, 212, 194), (4, 212, 252), (5, 400, 394), (6, 640, 394), (7, 20, 326), (8, 640, 326)], w=430)
items([
    (1, "<b>Réseau</b> créé par l'interrupteur. <b>Éteint à chaque allumage.</b>"),
    (2, "<b>Code</b> à saisir sur le téléphone, créé au hasard puis conservé."),
    (3, "<b>Adresse</b> à ouvrir une fois connecté. Le téléphone propose aussi « Se connecter au réseau » : le toucher ouvre directement la page (portail captif, données mobiles allumées ou non). « Pas d'Internet » : c'est normal."),
    (4, "<b>État</b> et nombre d'appareils connectés (2 au plus)."),
    (5, "<b>Activer / Couper</b> : bobines désarmées."),
    (6, "<b>Nouveau code</b> : déconnecte les appareils déjà connus."),
    (7, "<b>Mode</b>. TÉLÉPHONE : l'interrupteur crée son réseau THUNDER-LINK. PC FIXE / BOX : il rejoint le Wi-Fi de la maison ; ouvrir l'adresse affichée (ou http://interrupteur.local) sur n'importe quel PC du réseau, même en Ethernet. La page demande alors le code ; sans lui, STOP seulement."),
    (8, "<b>Choisir la box</b> (Wi-Fi coupé) : recherche, puis code de la box au clavier. Il est enregistré dans la carte. Réseaux 2,4 GHz protégés uniquement."),
])
para("<b>Dans la page</b> (téléphone ou PC ; sur PC, valeurs à taper et <b>Échap = STOP</b>) : état, notes et duty de chaque bobine, réglages Transient par bobine, ontime MIDI, arrêt des impulsions et gros <b>STOP</b>. "
     "<b>Impossible depuis le téléphone</b> : armer, acquitter, lancer. Les réglages gardent les limites des profils.")
para("<b>Musique</b> (page web) : titre en cours, barre de progression (cliquer pour aller à un endroit), lecture / pause / arrêt, liste avec recherche ; ▶ lit un titre, ⚙ ouvre ses réglages : "
     "pistes (canal d'origine, canal imposé, muette), grille canaux -&gt; bobines avec la ligne « pistes » (cliquer : leurs noms), effet immédiat s'il joue, puis ENREGISTRER (bobines désarmées). "
     "Le web ne lance jamais le mode MIDI : sans LANCER sur l'écran, la lecture reste en pause.")
para("<b>Le STOP du téléphone est un confort, pas une sécurité</b> : près d'une bobine le Wi-Fi peut décrocher. Garder le bouton coup de poing à portée.")

page("Lecteur de fichiers MIDI (mémoire interne)")
shot("lecteur", [(1, 22, 80), (2, 120, 80), (3, 742, 70), (4, 742, 140), (5, 16, 328), (6, 300, 348), (7, 548, 336), (8, 16, 392), (9, 222, 392), (10, 332, 392), (11, 442, 392), (12, 548, 392), (13, 628, 392), (14, 712, 392)], w=460)
items([
    (1, "<b>Playlist</b> : toucher la case met le titre dans la playlist ; elle montre son <b>numéro de passage</b> (ordre des appuis). Retoucher : retiré, les suivants avancent. La playlist est gardée."),
    (2, "<b>Titres</b> : d'abord ceux en <b>MÉM</b>oire (toujours là), puis ceux de la carte <b>SD</b>. <b>Appui court : lire</b> (le mode MIDI se lance s'il ne l'est pas). <b>Appui long (0,8 s) : réglages du morceau</b>."),
    (3, "<b>Flèches</b> au bout de la barre : page précédente / suivante (grisées en haut ou en bas de la liste)."),
    (4, "<b>Curseur</b> : le glisser pour parcourir toute la liste ; sa taille montre la part visible."),
    (5, "<b>État</b>, titre, et sa place dans la playlist (« [2/5] »). Le titre joué s'affiche aussi dans la <b>barre d'état</b>, sur toutes les pages."),
    (6, "<b>Barre de progression</b> : toucher ou glisser pour aller à un endroit du morceau (saut au relâchement ; notes coupées, programmes et volume remis comme à cet endroit). Dessous : temps, durée et ce qui manque pour entendre."),
    (7, "<b>Arrêter</b> la lecture (notes coupées, pas d'enchaînement)."),
    (8, "<b>MIDI</b> (en vert) : page MIDI, sans couper la lecture."),
    (9, "<b>Boucle</b> (plein = actif) : un titre seul se répète ; la playlist reprend au n°1 ; précédent / suivant tournent en rond."),
    (10, "<b>Aléatoire</b> : dans la playlist si le titre est coché, sinon dans toute la liste ; aucun titre rejoué avant les autres ; fin quand tout est joué, sauf boucle. Les deux modes reviennent coupés à l'allumage."),
    (11, "<b>A-Z</b> : grille des lettres ; toucher une lettre va au premier titre qui commence par elle."),
    (12, "<b>Précédent</b> : après 3 s de lecture, début du titre ; sinon le titre d'avant (dans la playlist : le numéro d'avant)."),
    (13, "<b>Lire / Pause / Reprendre</b>. Titre choisi hors playlist et playlist non vide : elle démarre au n°1. Sans aucun titre : <b>Chercher</b> la carte."),
    (14, "<b>Suivant</b> (dans la playlist : le numéro suivant ; en aléatoire : au hasard)."),
])
para("<b>Enchaînement</b> : à la fin d'un titre de la playlist, le suivant démarre seul (mode MIDI en marche). "
     "Le fichier joue comme une troisième entrée MIDI : mêmes enveloppes, profils et limites que l'USB et la prise DIN. "
     "<b>Si le mode MIDI s'arrête</b> (STOP, arrêt, autre mode), la lecture se met en pause et <b>ne repart jamais seule</b>.")
page("Réglages d'un morceau")
shot("morceau", [(1, 86, 20), (2, 96, 70), (7, 30, 94), (3, 222, 392), (6, 356, 392), (4, 490, 392), (5, 666, 392)], w=430)
items([
    (1, "<b>Réglages du morceau</b> (appui long sur un titre). Par défaut, un morceau suit la page CANAUX."),
    (2, "<b>Canaux -&gt; bobines</b> pour ce morceau, comme la page CANAUX. Canaux absents du morceau : en sombre. Effet immédiat si ce morceau joue."),
    (7, "<b>Ligne « pist. »</b> : sous chaque canal, la piste qui y joue (« 2+ » : plusieurs). La toucher affiche les noms en haut (« Canal 1 : 2 Melodie, 4 Guitare »). L'analyse des pistes se fait aussi pendant une lecture."),
    (3, "<b>Général</b> (deux appuis) : oublie le réglage propre, le morceau suit de nouveau la page CANAUX."),
    (6, "<b>Pistes</b> : canal de chaque piste (page suivante)."),
    (4, "<b>Enregistrer</b> dans la carte (bobines désarmées). 64 morceaux réglés au plus."),
    (5, "<b>Lire</b> ce morceau avec ce réglage."),
])
shot("pistes", [(1, 20, 76), (2, 536, 76)], w=360)
items([
    (1, "<b>Piste</b> : numéro, nom (s'il y en a un) et nombre de notes. Sans note : en gris. 16 pistes au plus."),
    (2, "<b>Son canal</b> : origine (« c3 » ou ORIG), canal imposé (« canal 5 », en orange) ou MUETTE (rouge). Toucher la piste : page de choix."),
])
page("Canal d'une piste")
shot("canal", [(1, 20, 86), (2, 20, 242), (3, 410, 242)], w=430)
items([
    (1, "<b>Canaux 1 à 16</b> : la piste joue sur ce canal. Le choix actuel est plein ; le canal d'origine est souligné en orange."),
    (2, "<b>Origine</b> : la piste garde son canal (indiqué entre parenthèses s'il est unique)."),
    (3, "<b>Muette</b> : la piste ne joue pas (ses coupures et sa pédale passent encore). Effet immédiat si le morceau joue ; ENREGISTRER sur la page du morceau ; flèche : rien de changé."),
])

# ------------------------------------------------------------------ 4
page("Bobines")
shot("bobines", [(1, 16, 126), (5, 112, 126), (2, 200, 126), (3, 392, 126), (4, 548, 392)], w=430)
items([
    (1, "<b>Nom</b> de la bobine (« Bobine 3 » par défaut) : le toucher ouvre le clavier ; vide = nom par défaut. Il apparaît aussi sur la fiche, la cible Transient et la page web."),
    (5, "<b>Sortie</b> : sur quelle sortie (GPIO) la bobine est câblée. La toucher ouvre le choix des 6 sorties ; une sortie déjà prise : les deux bobines échangent (jamais deux bobines sur la même sortie). Bobines désarmées. Le profil et les limites suivent la bobine."),
    (2, "<b>Profil</b> : le toucher ouvre la liste pour en choisir un autre."),
    (3, "<b>Limites</b> : toucher une valeur ouvre la fiche de <b>cette bobine seulement</b>. Si le profil est partagé, un profil « Bobine n » est créé pour elle ; les autres ne changent pas. <b>Toutes les bobines doivent être désarmées</b> (comme pour le nom)."),
    (4, "<b>Lancer / Arrêter</b> reste disponible ici."),
])
shot("sortie", [(1, 16, 82)], w=380)
items([
    (1, "<b>Six sorties</b> avec leur GPIO et la bobine qui l'occupe ; la sortie de la bobine choisie est pleine."),
])
para("<b>Bobines en service</b> (bouton en bas à gauche, deux appuis, bobines désarmées) : <b>4 ou 6</b>. "
     "Avec 4, les bobines 5 et 6 disparaissent partout (accueil, Transient, MIDI, canaux, page web) et ne peuvent plus être armées ; "
     "les 4 autres prennent toute la largeur. Le choix est gardé.")
h2("Profils")
shot("profils", [(1, 250, 94), (2, 658, 72), (3, 196, 390), (4, 640, 394)], w=430)
items([
    (1, "<b>Un profil par ligne</b>, 6 par page, 32 au plus : nom, ontime max, duty max. Toucher pour ouvrir sa fiche, ou pour le choisir si on vient de la page Bobines (le profil actuel y est en vert plein)."),
    (2, "<b>Bobines</b> qui utilisent ce profil."),
    (3, "<b>&lt; et &gt;</b> : page précédente, suivante."),
    (4, "<b>Nouveau</b> : crée un profil prudent (50 µs, 2 %, offtime 100 µs) à modifier."),
])

# ------------------------------------------------------------------ 5
page("Profil (fiche)")
shot("profil", [(1, 228, 88), (2, 228, 178), (3, 190, 394), (4, 340, 394), (5, 496, 394), (6, 22, 394)], w=430)
items([
    (1, "<b>Nom</b> : 16 caractères au plus. Toucher pour ouvrir le clavier."),
    (2, "<b>Valeurs</b> : toucher pour modifier. Voir le tableau."),
    (3, "<b>Dupliquer</b> : copie à renommer ; n'existe qu'une fois enregistrée."),
    (4, "<b>Supprimer</b> : deux appuis rapprochés. Refusé si une bobine l'utilise ou si c'est le dernier. Devient « Abandonner » pour un profil pas encore enregistré. Copie et suppression n'apparaissent pas quand on vient de la page Bobines."),
    (5, "<b>Enregistrer</b> : plein quand il y a des changements. <b>Bobines désarmées obligatoires.</b> Les bobines concernées prennent aussitôt les nouvelles limites."),
    (6, "<b>Retour</b> : avec des changements non enregistrés, demande un second appui."),
])
table(["Valeur", "Plage", "Effet"], [
    ["Ontime min", "0 à 1000 µs", "Une impulsion plus courte n'est pas émise."],
    ["Ontime max", "2 à 1000 µs", "Aucune impulsion plus longue. Doit tenir dans le duty de 100 ms (0,1 % : 100 µs au plus)."],
    ["Offtime min", "10 à 60000 µs", "Silence obligatoire entre deux impulsions."],
    ["Duty max", "0,1 à 20 %", "Jamais dépassé sur 100 ms, quelle que soit la période. En continu, on atteint environ 95 % de la limite."],
    ["Canaux", "1 à 16", "Canaux MIDI que cette bobine peut jouer (une page de 16 boutons, TOUS, AUCUN). Une note joue si le profil <b>et</b> la grille CANAUX l'autorisent."],
    ["Voix max", "1 à 16", "Notes simultanées. En MIDI, les plus récentes sont gardées."],
], [80, 100, 331])

# ------------------------------------------------------------------ 6
page("Saisie (clavier)")
shot("clavier", [(1, 200, 80), (2, 16, 130), (3, 186, 394), (4, 274, 394), (5, 392, 394), (6, 512, 394), (7, 22, 394)], w=430)
items([
    (1, "<b>Valeur en cours.</b> En vert sombre : l'ancienne, remplacée dès la première touche."),
    (2, "<b>Lettres et chiffres</b>, disposition AZERTY."),
    (3, "<b>Maj</b> : plein = majuscules, contour = minuscules."),
    (4, "<b>Espace.</b>"),
    (5, "<b>Effacer</b> : dernier caractère (ou toute l'ancienne valeur d'un nombre)."),
    (6, "<b>OK</b> : valide et revient à la fiche. Il reste à y toucher Enregistrer."),
    (7, "<b>Annuler</b> : revient sans rien changer."),
])
y -= 2
shot("nombre", [(8, 190, 72)], w=330)
items([(8, "<b>Nombres</b> : pavé numérique. Le point ne sert qu'au duty, avec une décimale (7.5). Hors plage, la valeur est refusée et la plage permise s'affiche.")])

# ------------------------------------------------------------------ 7
page("Arrêts et messages")
shot("arret", [(1, 318, 10)], w=330)
items([
    (1, "<b>Bandeau rouge</b> : cause de l'arrêt (E-STOP OUVERT, ARRÊT WEB...). Le toucher pour acquitter. Un arrêt annule aussi l'appui en cours (armement, réglage maintenu)."),
])
h2("Après un arrêt, rien ne repart seul")
para("<b>1.</b> Supprimer la cause (relâcher le coup de poing).  <b>2.</b> Toucher le bandeau rouge pour acquitter.  <b>3.</b> Réarmer chaque bobine (0,8 s).  <b>4.</b> Toucher le triangle vert.")
table(["Message", "Signification", "Que faire"], [
    ["PRÊT", "Aucun arrêt, surveillances correctes.", "Rien."],
    ["PRÊT // E-STOP DÉSACTIVÉ", "L'entrée E-stop est ignorée.", "Réactiver avant toute bobine."],
    ["E-STOP OUVERT", "Contact ouvert ou fil coupé (si E-stop activé).", "Fermer le contact."],
    ["ÉCRAN PERDU", "L'écran n'a pas répondu pendant 0,75 s.", "Vérifier câble et alimentation, acquitter."],
    ["MOTEUR BLOQUÉ", "Le calcul du signal s'est arrêté plus de 0,1 s.", "Redémarrer la carte, à signaler."],
    ["DÉFAUT INTERNE", "Erreur du programme.", "Redémarrer, à signaler."],
    ["Cause encore présente", "Acquit refusé.", "Supprimer la cause d'abord."],
    ["Surveillance non prête", "Armement refusé.", "Attendre une seconde, réessayer."],
    ["Désarmer toutes les bobines", "Profils verrouillés.", "Désarmer, puis recommencer."],
    ["Réessayer", "Sortie encore occupée.", "Attendre un instant."],
    ["Échec d'enregistrement", "Écriture en flash impossible.", "L'ancien profil est conservé ; à signaler."],
], [140, 200, 171])
h2("Plafonds")
para("Plafonds du programme : 1000 µs d'ontime, 20 % de duty, quel que soit le profil. Lecteur sur carte microSD : pas encore fait. "
     "Liaison écran : 921600 bauds après le démarrage (115200 si l'écran ne suit pas).")
c.save()
