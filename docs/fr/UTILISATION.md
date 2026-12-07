# Utilisation

Le même manuel, en plus court, est sur l'écran : PARAMÈTRES > DOCUMENTATION. Chaque page de l'écran est
annotée dans [`Guide_interface.pdf`](Guide_interface.pdf).

## Le principe

Thunder Link commande jusqu'à 6 bobines Tesla par fibre optique.

1. **Choisir le profil** de chaque bobine (PARAMÈTRES > BOBINES) : il fixe ses limites.
2. **Armer** les bobines voulues : maintenir leur numéro **0,8 s**.
3. **Régler l'ontime** (Transient ou MIDI), puis **lancer** avec le triangle vert.

Seules les bobines armées tirent. À l'allumage, tout est désarmé et l'ontime vaut 0. Un appui court sur une
bobine armée la désarme aussitôt.

**Ne jamais brancher une bobine sans l'arrêt d'urgence physique câblé, activé et essayé.**

## Accueil

Six tuiles :

| Tuile | Rôle |
|---|---|
| TRANSIENT, MIDI, LECTEUR | Les trois façons de jouer (en mode QCW, la tuile MIDI devient QCW) |
| PARAMÈTRES | Bobines, profils, Wi-Fi, couleurs, mode (tableau MIDI ou QCW), câblage, documentation |
| ÉTAT | Mode et marche ; jauges « charge » (bobine la plus chargée par rapport à sa limite) et « armées ». Toucher : marche ou arrêt du mode affiché |
| ARRÊT D'URGENCE | Coupe tout et désarme ; il faut ensuite acquitter puis réarmer |

En bas, les bobines : **vert** armée, **rouge** désarmée, **violet** elle joue ; dessous, le duty réel et les notes.
Le bandeau du haut donne l'état (PRÊT, ou la cause d'un arrêt en rouge).

## Transient

ONTIME, FRÉQUENCE (1 à 1000 Hz), CYCLES par salve (0 = continu), PAUSE entre salves.

- `-` et `+` : un cran ; maintenus, ils répètent. Le curseur se touche ou se glisse.
- Bobine : appui court = la régler seule (encore un appui = toutes) ; appui long = armer ou désarmer.
- Sous chaque bobine : l'ontime qu'elle jouera vraiment selon son profil.
- Duty en **jaune** : la demande dépasse la limite, l'ontime est réduit automatiquement.

## MIDI

Entrées : **USB** (avec le [logiciel PC](LOGICIEL_PC.md)), **prise DIN**, et le **lecteur**.

- **ONTIME** en % du maximum de chaque bobine.
- **CANAUX** : quel canal MIDI joue sur quelle bobine (grille 16 canaux × bobines).
- **ENVELOPPES** : AUTO (selon l'instrument du morceau) ou une forme imposée (ORGUE, PIANO, PAD, STACCATO,
  BASSE, LEGATO). NOUVELLE ENVELOPPE : faders Amount, Attack, Decay, Sustain, Release, essai en direct sur
  les bobines cochées ; ENREGISTRER la range dans PERSO 1 à 6 (supprimable).
- Fiche de chaque bobine : numéro (jauge quand elle joue), notes reçues, ontime et fréquence jouées.
- Au-dessus des fiches : pourquoi rien ne joue (aucun MIDI, pas lancé, pas armé, ontime à 0).
- **Tableau MIDI** (PARAMÈTRES > MODE) : SIMPLE, ou **PRO** façon table de mixage — faders d'ontime et
  d'enveloppe, interrupteurs **LIVE / PRESET** et **TOUTES / INDIVIDUEL** (bobine choisie sur sa fiche).
  Le réglage LIVE n'est pas enregistré : il est effacé à l'allumage.
- Canaux, enveloppes et instrument s'enregistrent seuls, 1,5 s après le dernier changement.

## QCW

Pour une bobine **QCW** (à rampe) : PARAMÈTRES > MODE > **QCW**, toutes les bobines désarmées. La bobine 2 devient
la QCW : sa sortie (sortie 2, GPIO19 par défaut) donne l'**ontime** au driver, celle de la bobine 3 (sortie 3,
GPIO21) le **PWM du buck** à 31,25 kHz, à filtrer côté buck. La bobine 3 ne s'arme plus (« BUCK QCW ») ; les
branchements, qui suivent BOBINES > SORTIE, sont rappelés à droite de la page QCW.

Un tir, d'après le générateur de rampe de Finn Hammer : buck au niveau WICK pendant 2 ms, ontime haut à 1 ms,
montée de WICK à WICK + AMPLITUDE, descente à 0, ontime coupé 1 ms après.

| Fader | Rôle |
|---|---|
| WICK | Niveau du buck avant la rampe (1 à 50 / 255) |
| ONTIME | Durée du tir, 3 à 23,6 ms |
| AMPLITUDE | Hauteur de la rampe (crête au plus 253 / 255) ; 0 à l'allumage |
| DESCENTE | Durée de la descente en % de la montée (5 à 100 %, 20 % au départ) ; l'ontime ne change pas |
| TIRS/S | Cadence en marche, 1 à 25 tirs par seconde |

- Appui long sur la bobine QCW : armer. **TIR** : un seul tir. **Triangle** : TIRS/S tirs par seconde.
- En haut : la forme du tir (buck en orange, ontime en dessous). À droite : crête du buck, duty, branchements.
- Les profils des bobines ne s'appliquent pas à la QCW ; ses plafonds sont fixes (voir [Sécurité](SECURITE.md), « Mode QCW »).
- Revenir à SIMPLE ou PRO (bobines désarmées) rend leurs rôles normaux aux bobines 2 et 3.

## Lecteur

Joue les fichiers de la **mémoire interne** (voir [Installation § 7](INSTALLATION.md#7-mémoire-midi-facultatif))
puis ceux de la **carte microSD** (dossier `MIDI` ou racine, module câblé selon `Guide_module_SD.pdf`).
Pour ajouter des morceaux, le plus simple est de copier des fichiers `.mid` sur la carte microSD et de l'insérer.

- Appui court sur un titre : le lire. Appui long : réglages du morceau.
- Case de gauche : **playlist**, avec le numéro de passage (ordre des appuis). À la fin d'un titre de la
  playlist, le suivant démarre.
- Barre de progression : toucher ou glisser pour aller à un endroit.
- En bas : MIDI, boucle, aléatoire, A–Z, précédent, lecture / pause, suivant.
  Boucle : titre seul répété, ou playlist qui reprend. Aléatoire : sans répétition.

**Réglages d'un morceau** : grille canaux → bobines propre au titre (sinon il suit la page CANAUX) ; ligne
« pist. » : pistes de chaque canal (la toucher affiche leurs noms) ; PISTES : choisir le canal d'une piste
(1 à 16), son canal d'origine, ou la rendre MUETTE. ENREGISTRER exige des bobines désarmées. Les changements
s'entendent tout de suite si le titre joue.

## Paramètres

| Page | Contenu |
|---|---|
| BOBINES | Nom (le toucher), profil et limites de chaque bobine ; colonne SORTIE : sortie physique de chaque bobine ; 4 ou 6 bobines en service |
| PROFILS | Ontime min et max, offtime min, duty max, voix, canaux ; créer, dupliquer, supprimer |
| WI-FI | Réseau THUNDER-LINK pour le téléphone, ou box pour un PC fixe |
| COULEURS | Six palettes ; les couleurs des bobines ne changent jamais |
| MODE | Tableau MIDI SIMPLE ou PRO, ou QCW (voir [QCW](#qcw)) ; bobines désarmées pour passer en QCW ou en sortir |
| CÂBLAGE | Schémas de branchement, dessinés à partir des broches du programme |
| DOCUMENTATION | Le manuel |

Tout enregistrement (profils, noms, sorties, réglages) exige des bobines **désarmées**.

## Page web

- **Téléphone** : PARAMÈTRES > WI-FI, mode TÉLÉPHONE, Activer. Se connecter au réseau `THUNDER-LINK` avec le
  code affiché, puis toucher « Se connecter au réseau » (portail captif).
- **PC fixe** : mode BOX, choisir la box ; ouvrir l'adresse affichée (ou `http://interrupteur.local`) et taper
  le code.
- On y voit l'état et les bobines, on règle le Transient et l'ontime MIDI, on gère la musique (titre, progression,
  lecture, liste, réglages des morceaux). Sur PC, **Échap = STOP**.
- **Impossible depuis la page** : armer, acquitter, lancer. Son STOP est un confort, pas une sécurité : près
  d'une bobine, le Wi-Fi peut décrocher.

Le Wi-Fi est éteint par défaut.

## Arrêts

Une cause d'arrêt coupe les sorties, **désarme toutes les bobines** et reste affichée en rouge en haut de l'écran.

| Message | Cause |
|---|---|
| E-STOP OUVERT | Bouton coup de poing enfoncé, ou fil coupé |
| ÉCRAN PERDU | L'écran ne répond plus depuis 0,75 s |
| ARRÊT ÉCRAN | Tuile ARRÊT D'URGENCE touchée |
| ARRÊT WEB | STOP de la page web |
| MOTEUR BLOQUÉ | Le moteur d'impulsions ne répond plus |

Après un arrêt, **rien ne repart seul** :

1. supprimer la cause (relâcher le bouton…) ;
2. toucher le bandeau rouge pour acquitter ;
3. réarmer chaque bobine (appui long) ;
4. relancer avec le triangle vert.

Plafonds du programme, quel que soit le profil : **1000 µs d'ontime, 20 % de duty**. Voir [`SECURITE.md`](SECURITE.md).
