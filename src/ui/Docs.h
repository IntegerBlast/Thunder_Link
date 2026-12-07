/*
 * Pages d'aide affichees sur l'ecran : schemas de cablage (dessines a partir des
 * broches de Config.h) et manuel d'utilisation. Donnees seulement ; UI les dessine.
 * Police de l'ecran : Latin-1 (pas de Omega : "ohms", "k").
 */

#pragma once

#include <stdint.h>
#include "../Config.h"

namespace Docs
{
// Formes d'un schema, en coordonnees logiques de l'interface (x 16..658, y 70..380).
enum Kind : uint8_t { BOX, LINE, TEXT, HEAD };
// Couleurs : celles de la palette (ACC, TXT, MUT, ORG) ou fixes (fils).
enum Col : uint8_t { ACC, TXT, MUT, ORG, RED, YEL, BLU, GRY, GRN };
// Arguments speciaux du texte : ARG_OUTS = liste des sorties ; ARG_ESTOP = etat logiciel.
static constexpr int16_t ARG_NONE = -1, ARG_OUTS = -2, ARG_ESTOP = -3, ARG_SD = -4;

struct Shape
{
    uint8_t     kind, col;
    int16_t     x, y, w, h;   // LINE : de (x, y) a (x + w, y + h)
    const char* text;         // BOX : etiquette en haut ; TEXT / HEAD : une ligne (printf avec a, b)
    int16_t     a, b;
};

struct Sheet
{
    const char*  title;
    const Shape* shapes;
    uint8_t      count;
};

// ------------------------------------------------------------------ cablage
static const Shape W_ALL[] = {
    {BOX, ACC, 262, 150, 140, 110, "ESP32", ARG_NONE, 0},
    {BOX, BLU, 24, 82, 150, 56, "Écran Nextion", ARG_NONE, 0},
    {TEXT, MUT, 24, 140, 230, 0, "GPIO%d -> RX, GPIO%d <- TX", PIN_NEXTION_TX, PIN_NEXTION_RX},
    {BOX, BLU, 24, 222, 150, 56, "Prise MIDI DIN", ARG_NONE, 0},
    {TEXT, MUT, 24, 280, 230, 0, "6N138 -> GPIO%d", PIN_MIDI_RX, 0},
    {BOX, GRN, 490, 82, 160, 56, "6 fibres : GPIO", ARG_NONE, 0},
    {TEXT, MUT, 476, 140, 182, 0, "%s", ARG_OUTS, 0},
    {BOX, RED, 490, 186, 160, 50, "Arrêt d'urgence", ARG_NONE, 0},
    {TEXT, MUT, 490, 238, 168, 0, "GPIO%d, contact NF", PIN_ESTOP, 0},
    {BOX, GRY, 490, 270, 160, 50, "Carte microSD", ARG_NONE, 0},
    {TEXT, MUT, 476, 322, 182, 0, "GPIO %s", ARG_SD, 0},
    {BOX, RED, 262, 300, 140, 50, "Alim. 5 V 2 A", ARG_NONE, 0},
    {TEXT, MUT, 24, 352, 400, 0, "USB : PC (Thunder Link, mises à jour)", ARG_NONE, 0},
    {LINE, YEL, 174, 110, 88, 62, nullptr, 0, 0},
    {LINE, BLU, 174, 250, 88, -20, nullptr, 0, 0},
    {LINE, GRN, 402, 172, 88, -62, nullptr, 0, 0},
    {LINE, RED, 402, 205, 88, 6, nullptr, 0, 0},
    {LINE, GRY, 402, 240, 88, 50, nullptr, 0, 0},
    {LINE, RED, 332, 260, 0, 40, nullptr, 0, 0},
};

static const Shape W_OUT[] = {
    {HEAD, ORG, 16, 72, 642, 0, "Une voie par bobine, six fois :", ARG_NONE, 0},
    {TEXT, TXT, 16, 100, 642, 0, "GPIO -> 1 k -> base d'un transistor NPN (BC337, 2N2222)", ARG_NONE, 0},
    {TEXT, TXT, 16, 128, 642, 0, "10 k entre base et masse : LED éteinte au démarrage et au flash", ARG_NONE, 0},
    {TEXT, TXT, 16, 156, 642, 0, "Collecteur -> LED de l'émetteur fibre -> R LED -> +5 V", ARG_NONE, 0},
    {TEXT, RED, 16, 184, 642, 0, "+5 V des émetteurs par le 2e contact de l'arrêt d'urgence", ARG_NONE, 0},
    {TEXT, TXT, 16, 212, 642, 0, "R LED : HFBR-1414 47 ohms (60 mA) ; IF-E96 100 ohms (30 mA)", ARG_NONE, 0},
    {TEXT, TXT, 16, 240, 642, 0, "Niveau haut = LED allumée = impulsion", ARG_NONE, 0},
    {HEAD, ORG, 16, 276, 642, 0, "Broches :", ARG_NONE, 0},
    {TEXT, GRN, 16, 304, 200, 0, "Sortie 1 : GPIO%d", 1, PIN_OUTPUTS[0]},
    {TEXT, GRN, 230, 304, 200, 0, "Sortie 2 : GPIO%d", 2, PIN_OUTPUTS[1]},
    {TEXT, GRN, 444, 304, 200, 0, "Sortie 3 : GPIO%d", 3, PIN_OUTPUTS[2]},
    {TEXT, GRN, 16, 332, 200, 0, "Sortie 4 : GPIO%d", 4, PIN_OUTPUTS[3]},
    {TEXT, GRN, 230, 332, 200, 0, "Sortie 5 : GPIO%d", 5, PIN_OUTPUTS[4]},
    {TEXT, GRN, 444, 332, 200, 0, "Sortie 6 : GPIO%d", 6, PIN_OUTPUTS[5]},
};

static const Shape W_SCREEN[] = {
    {BOX, ACC, 24, 82, 190, 180, "ESP32", ARG_NONE, 0},
    {TEXT, RED, 34, 116, 170, 0, "5V / VIN", ARG_NONE, 0},
    {TEXT, TXT, 34, 151, 170, 0, "GND", ARG_NONE, 0},
    {TEXT, YEL, 34, 186, 170, 0, "GPIO%d (TX)", PIN_NEXTION_TX, 0},
    {TEXT, BLU, 34, 221, 170, 0, "GPIO%d (RX)", PIN_NEXTION_RX, 0},
    {BOX, BLU, 444, 82, 190, 180, "Écran Nextion", ARG_NONE, 0},
    {TEXT, RED, 454, 116, 170, 0, "+5V (rouge)", ARG_NONE, 0},
    {TEXT, TXT, 454, 151, 170, 0, "GND (noir)", ARG_NONE, 0},
    {TEXT, YEL, 454, 186, 170, 0, "RX (jaune)", ARG_NONE, 0},
    {TEXT, BLU, 454, 221, 170, 0, "TX (bleu)", ARG_NONE, 0},
    {LINE, RED, 214, 130, 230, 0, nullptr, 0, 0},
    {LINE, GRY, 214, 165, 230, 0, nullptr, 0, 0},
    {LINE, YEL, 214, 200, 230, 0, nullptr, 0, 0},
    {LINE, BLU, 214, 235, 230, 0, nullptr, 0, 0},
    {TEXT, TXT, 16, 280, 642, 0, "Fils croisés : TX de l'un vers RX de l'autre.", ARG_NONE, 0},
    {TEXT, TXT, 16, 308, 642, 0, "Alimentation 5 V 2 A séparée : l'écran prend 0,5 A.", ARG_NONE, 0},
    {TEXT, TXT, 16, 336, 642, 0, "Écran muet 0,75 s : ÉCRAN PERDU, tout s'arrête.", ARG_NONE, 0},
};

static const Shape W_MIDI[] = {
    {BOX, BLU, 24, 82, 130, 90, "Prise DIN", ARG_NONE, 0},
    {TEXT, TXT, 34, 112, 110, 0, "broche 4", ARG_NONE, 0},
    {TEXT, TXT, 34, 140, 110, 0, "broche 5", ARG_NONE, 0},
    {LINE, BLU, 154, 126, 96, 0, nullptr, 0, 0},
    {LINE, GRY, 154, 154, 96, 0, nullptr, 0, 0},
    {BOX, ACC, 250, 82, 150, 90, "6N138", ARG_NONE, 0},
    {LINE, BLU, 400, 126, 80, 0, nullptr, 0, 0},
    {BOX, ACC, 480, 82, 160, 90, "ESP32", ARG_NONE, 0},
    {TEXT, BLU, 490, 126, 140, 0, "GPIO%d", PIN_MIDI_RX, 0},
    {TEXT, TXT, 16, 196, 642, 0, "4 -> 220 ohms -> anode (2) ; 5 -> cathode (3)", ARG_NONE, 0},
    {TEXT, TXT, 16, 224, 642, 0, "Diode 1N4148 en inverse entre 2 et 3", ARG_NONE, 0},
    {TEXT, TXT, 16, 252, 642, 0, "Sortie (6) -> GPIO%d, et 1 k vers 3V3", PIN_MIDI_RX, 0},
    {TEXT, TXT, 16, 280, 642, 0, "Broche 7 -> 4,7 k vers la masse ; VCC (8) 3V3, GND (5)", ARG_NONE, 0},
    {TEXT, TXT, 16, 308, 642, 0, "100 nF entre 8 et 5, au plus près du 6N138", ARG_NONE, 0},
    {TEXT, ORG, 16, 336, 642, 0, "Rien reçu (DIN à 0 sur la page MIDI) : inverser 4 et 5", ARG_NONE, 0},
};

static const Shape W_ESTOP[] = {
    {BOX, RED, 24, 82, 200, 100, "Coup de poing", ARG_NONE, 0},
    {TEXT, TXT, 34, 112, 180, 0, "contact NF 1", ARG_NONE, 0},
    {TEXT, RED, 34, 144, 180, 0, "contact NF 2", ARG_NONE, 0},
    {LINE, YEL, 224, 126, 76, 0, nullptr, 0, 0},
    {BOX, ACC, 300, 82, 170, 70, "1 k, 10 k, 100 nF", ARG_NONE, 0},
    {LINE, YEL, 470, 126, 50, 0, nullptr, 0, 0},
    {BOX, ACC, 520, 82, 120, 70, "ESP32", ARG_NONE, 0},
    {TEXT, YEL, 530, 112, 100, 0, "GPIO%d", PIN_ESTOP, 0},
    {LINE, RED, 224, 158, 76, 34, nullptr, 0, 0},
    {TEXT, RED, 310, 180, 348, 0, "coupe le +5 V des émetteurs", ARG_NONE, 0},
    {TEXT, TXT, 16, 224, 642, 0, "3V3 -> NF 1 -> 1 k -> GPIO%d ; 10 k et 100 nF vers la masse", PIN_ESTOP, 0},
    {TEXT, TXT, 16, 252, 642, 0, "Fermé = marche. Ouvert ou fil coupé = arrêt, tout désarmé.", ARG_NONE, 0},
    {TEXT, TXT, 16, 280, 642, 0, "Après un arrêt : refermer, acquitter, réarmer chaque bobine.", ARG_NONE, 0},
    {TEXT, RED, 16, 316, 642, 0, "Logiciel : %s", ARG_ESTOP, 0},
};

static const Shape W_SD[] = {
    {HEAD, ORG, 16, 72, 642, 0, "Module microSD en 3,3 V (lecteur de fichiers MIDI)", ARG_NONE, 0},
    {TEXT, TXT, 16, 104, 642, 0, "SCK -> GPIO%d", PIN_SD_SCK, 0},
    {TEXT, TXT, 16, 132, 642, 0, "MOSI -> GPIO%d", PIN_SD_MOSI, 0},
    {TEXT, YEL, 16, 160, 642, 0, "MISO -> GPIO%d, et 10 k vers 3V3 (obligatoire)", PIN_SD_MISO, 0},
    {TEXT, TXT, 16, 188, 642, 0, "CS -> GPIO%d, et 10 k vers 3V3", PIN_SD_CS, 0},
    {TEXT, TXT, 16, 216, 642, 0, "VCC 3V3, GND commun ; 100 nF + 10 µF près du module", ARG_NONE, 0},
    {TEXT, TXT, 16, 252, 642, 0, "Fils de moins de 15 cm.", ARG_NONE, 0},
    {TEXT, TXT, 16, 280, 642, 0, "Carte FAT32, 32 Go au plus.", ARG_NONE, 0},
    {TEXT, TXT, 16, 308, 642, 0, "Fichiers .mid à la racine ou dans le dossier midi.", ARG_NONE, 0},
    {TEXT, MUT, 16, 344, 642, 0, "Détails : Guide_module_SD.pdf", ARG_NONE, 0},
};

#define DOCS_N(a) (uint8_t) (sizeof(a) / sizeof(a[0]))
static const Sheet WIRING[] = {
    {"Vue d'ensemble", W_ALL, DOCS_N(W_ALL)},
    {"Sorties vers les fibres", W_OUT, DOCS_N(W_OUT)},
    {"Écran Nextion", W_SCREEN, DOCS_N(W_SCREEN)},
    {"MIDI : prise DIN", W_MIDI, DOCS_N(W_MIDI)},
    {"Arrêt d'urgence", W_ESTOP, DOCS_N(W_ESTOP)},
    {"Carte microSD", W_SD, DOCS_N(W_SD)},
};
static constexpr int WIRING_COUNT = (int) (sizeof(WIRING) / sizeof(WIRING[0]));

// ------------------------------------------------------------------ manuel
// Titre, puis texte : \n = nouveau paragraphe. Coupe automatique a la largeur.
struct Page { const char* title; const char* text; };
static const Page MANUAL[] = {
    {"Principe",
     "Thunder Link commande jusqu'à 6 bobines Tesla par fibre optique.\n"
     "1. Choisir le profil de chaque bobine (Paramètres > Bobines) : il fixe ses limites.\n"
     "2. Armer les bobines voulues : maintenir leur numéro 0,8 s.\n"
     "3. Régler l'ontime (Transient ou MIDI), puis lancer avec le triangle vert.\n"
     "Seules les bobines armées tirent. À l'allumage, tout est désarmé et l'ontime vaut 0. "
     "Un appui court sur une bobine armée la désarme aussitôt.\n"
     "Ne jamais brancher une bobine sans l'arrêt d'urgence physique câblé et activé."},
    {"Accueil",
     "TRANSIENT, MIDI, LECTEUR : les trois façons de jouer.\n"
     "PARAMÈTRES : bobines, profils, Wi-Fi, couleurs, câblage, documentation.\n"
     "ÉTAT : mode et marche ; jauges charge (bobine la plus chargée / sa limite) et armées. "
     "Toucher : marche ou arrêt du mode affiché.\n"
     "ARRÊT D'URGENCE : coupe tout et désarme ; acquitter puis réarmer.\n"
     "En bas, les bobines : vert armée, rouge désarmée, violet elle joue ; dessous, le duty réel et les notes."},
    {"Arrêts et messages",
     "Le message en haut donne l'état. Rouge : un arrêt ; le toucher pour acquitter, une fois la cause supprimée.\n"
     "Causes : E-STOP OUVERT, ÉCRAN PERDU, ARRÊT ÉCRAN, ARRÊT WEB, MOTEUR BLOQUÉ.\n"
     "Après un arrêt, rien ne repart seul : supprimer la cause, acquitter, réarmer chaque bobine, relancer.\n"
     "Tout enregistrement (profils, noms, réglages) exige des bobines désarmées.\n"
     "Plafonds : 1000 µs d'ontime, 20 % de duty, quel que soit le profil."},
    {"Transient",
     "ONTIME, FRÉQUENCE (1 à 1000 Hz), CYCLES par salve (0 = continu), PAUSE entre salves.\n"
     "- et + : un cran ; maintenus, ils répètent. Le curseur se touche ou se glisse.\n"
     "Bobine : appui court = la régler seule (à nouveau = toutes) ; appui long = armer ou désarmer.\n"
     "Sous chaque bobine : l'ontime qu'elle jouera vraiment selon son profil.\n"
     "Duty en jaune : la demande dépasse la limite, l'ontime est réduit tout seul."},
    {"MIDI",
     "Entrées : USB (ThunderLink.exe sur le PC), prise DIN, et le lecteur.\n"
     "ONTIME en % du maximum de chaque bobine. CANAUX : quel canal joue sur quelle bobine. "
     "ENVELOPPES : AUTO ou UTILISER (instrument), NOUVELLE ENVELOPPE : faders, bobines cochées "
     "en direct, ENREGISTRER = PERSO dans la liste (supprimable).\n"
     "Fiche de chaque bobine : numéro (jauge quand elle joue), notes reçues, ontime et fréquence jouée.\n"
     "Au-dessus des fiches : pourquoi rien ne joue (aucun MIDI, pas lancé, pas armé, ontime à 0).\n"
     "Paramètres > MODE : PRO = faders ontime et enveloppe, interrupteurs LIVE / PRESET et "
     "TOUTES / INDIVIDUEL (bobine choisie sur sa fiche), forme de l'enveloppe après le titre.\n"
     "Canaux, enveloppes et instrument s'enregistrent seuls."},
    {"QCW",
     "Paramètres > MODE > QCW (bobines désarmées) : la bobine 2 devient une QCW. Sa sortie donne l'ontime "
     "(driver), celle de la bobine 3 le PWM du buck (31,25 kHz, filtré côté buck) ; la bobine 3 ne s'arme plus. "
     "La tuile MIDI devient QCW.\n"
     "Un tir (rampe de Finn Hammer) : buck au WICK 2 ms, ontime à 1 ms, rampe de WICK à WICK + AMPLITUDE, "
     "descente à 0, ontime coupé 1 ms après. ONTIME : durée du tir. DESCENTE : durée de la descente en % "
     "de la montée (20 % comme Hammer) ; la montée s'ajuste, l'ontime ne change pas.\n"
     "Branchements à droite : ONTIME et BUCK, sortie et GPIO (BOBINES > SORTIE).\n"
     "Appui long sur QCW : armer. TIR : un tir. Triangle : TIRS/S tirs par seconde.\n"
     "Plafonds : ontime 23,6 ms, 25 tirs/s. Les profils ne s'appliquent pas à la QCW."},
    {"Lecteur",
     "Titres en MÉMOIRE puis ceux de la carte SD. Appui court : lire. Appui long : réglages du morceau.\n"
     "Case de gauche : playlist, avec le numéro de passage (ordre des appuis). À la fin d'un titre de la playlist, le suivant démarre.\n"
     "Barre de progression : toucher ou glisser pour aller à un endroit.\n"
     "En bas : MIDI, boucle, aléatoire, A-Z, précédent, lecture / pause, suivant.\n"
     "Boucle : titre seul répété, playlist qui reprend. Aléatoire : sans répétition."},
    {"Réglages d'un morceau",
     "Grille canaux -> bobines propre au titre (sinon il suit la page CANAUX).\n"
     "Ligne pist. : pistes de chaque canal ; la toucher affiche leurs noms.\n"
     "PISTES : toucher une piste pour choisir son canal (1 à 16), l'origine ou MUETTE.\n"
     "GÉNÉRAL : revenir à la page CANAUX. ENREGISTRER : bobines désarmées. LIRE : jouer ce titre.\n"
     "Les changements s'entendent tout de suite si le titre joue."},
    {"Paramètres",
     "BOBINES : nom (le toucher), profil et limites de chaque sortie ; 4 ou 6 bobines en service.\n"
     "PROFILS : ontime min et max, offtime min, duty max, voix, canaux ; créer, dupliquer, supprimer.\n"
     "WI-FI : réseau THUNDER-LINK pour le téléphone, ou box du PC fixe.\n"
     "COULEURS : six palettes ; les couleurs des bobines ne changent jamais.\n"
     "CÂBLAGE : schémas de branchement. DOCUMENTATION : ce manuel.\n"
     "MODE : tableau MIDI SIMPLE ou PRO, ou QCW (voir la page QCW)."},
    {"Page web",
     "Téléphone : PARAMÈTRES > WI-FI, mode TÉLÉPHONE, Activer. Se connecter à THUNDER-LINK avec le code affiché, "
     "puis toucher « Se connecter au réseau ».\n"
     "PC fixe : mode BOX ; ouvrir l'adresse affichée, taper le code.\n"
     "On y voit l'état et les bobines, on règle le Transient et l'ontime MIDI, on gère la musique.\n"
     "Impossible depuis la page : armer, acquitter, lancer. Son STOP est un confort, pas une sécurité."},
};
static constexpr int MANUAL_COUNT = (int) (sizeof(MANUAL) / sizeof(MANUAL[0]));
}
