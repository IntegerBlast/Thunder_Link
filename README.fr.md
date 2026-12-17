# Thunder Link

**Interrupteur pour bobines Tesla sur ESP32, avec écran tactile Nextion 7 pouces.**
Jusqu'à 6 bobines commandées par fibre optique : mode Transient, MIDI en direct (USB et prise DIN),
lecteur de fichiers MIDI (mémoire interne et carte microSD), **notes d'un morceau réparties sur plusieurs bobines**,
**pilotage d'une bobine QCW** (ontime et rampe du buck), page web de contrôle,
et un logiciel PC qui sert de pont MIDI et met à jour le boîtier.

*[English version](README.md)* — l'écran, la page web et le logiciel publiés sont en anglais ; cette documentation française donne les libellés français.

<p align="center">
  <img src="docs/photos/3579.jpg" alt="Le boîtier Thunder Link ouvert : valise orange, écran tactile 7 pouces sur le tableau MIDI PRO" height="420">
  <img src="docs/photos/3581.jpg" alt="Une bobine Tesla en marche commandée par Thunder Link : grands éclairs violets" height="420">
</p>

## Mise en route rapide (Windows, sans rien compiler)

**Première fois ?** Le guide [**Bien démarrer**](docs/fr/DEMARRAGE.md) reprend ces étapes une par une, en détail,
jusqu'à la première note jouée.

1. **Télécharger `ThunderLink.exe`** dans les [Releases](https://github.com/IntegerBlast/Thunder_Link/releases/latest).
   Si la carte n'apparaît pas comme port COM : [pilote USB CP210x](https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers).
2. **Flasher l'ESP32** : le brancher en USB, lancer `ThunderLink.exe`, choisir son port, cliquer
   **METTRE À JOUR LE BOÎTIER** puis accepter l'**installation complète** (environ 3 minutes).
3. **Préparer l'écran** (une seule fois) : copier `Syntherrupter_Nextion_NX8048P070_011.tft`, pris dans
   [ce zip de Syntherrupter](https://github.com/MMMZZZZ/Syntherrupter/releases/download/v4.3.0-beta.4/Syntherrupter_Firmwares_v4.3.0-beta.4.zip),
   seul sur une microSD FAT32, l'insérer dans l'écran Nextion et le mettre sous tension.
4. **Câbler**, hors tension et sans bobine. Les signaux de l'ESP32 sont en **3,3 V** : jamais de 5 V sur une
   broche GPIO ; toutes les masses sont reliées.

   [![Schéma de câblage : l'ESP32 et ce qui se branche sur chaque broche](docs/fr/images/cablage.png)](docs/fr/Plans_de_cablage.pdf)

   **→ [Plans de câblage complets (PDF)](docs/fr/Plans_de_cablage.pdf)** : une page par montage, avec les composants
   (sorties vers les émetteurs fibre, écran et alimentation, prise MIDI DIN, arrêt d'urgence). En résumé :

   | ESP32 | Relier à |
   |---|---|
   | 5V/VIN et GND | Alimentation 5 V 2 A, et +5V / GND de l'écran |
   | GPIO17 et GPIO16 | RX et TX de l'écran (fils croisés) |
   | GPIO34 | Arrêt d'urgence : 3V3 → bouton coup de poing (contact NF) → 1 kΩ → GPIO34, avec 10 kΩ et 100 nF vers GND. **Obligatoire** : sans lui, l'écran reste sur « E-STOP OUVERT » |
   | GPIO18, 19, 21, 22, 23, 27 | Sorties 1 à 6 : transistor NPN (1 kΩ en base, 10 kΩ base–masse) → émetteur fibre optique |

5. **Mettre sous tension** : le bandeau affiche « PRÊT ». Pour jouer depuis le PC, installer
   [loopMIDI](https://www.tobias-erichsen.de/software/loopmidi.html) (pilote MIDI virtuel, gratuit),
   cliquer CONNECTER dans `ThunderLink.exe`, puis choisir la sortie MIDI « Thunder Link » dans votre logiciel de musique.

Ensuite : [premiers pas à l'écran](docs/fr/UTILISATION.md) et, **avant toute bobine**, les essais de
l'[arrêt d'urgence](docs/fr/Guide_arret_urgence.pdf). La mémoire MIDI installée contient 12 morceaux du domaine public (Bach, Beethoven,
Pachelbel, Grieg, Joplin…, liste dans [`tools/midi_public.txt`](tools/midi_public.txt)) .
**Pour ajouter vos morceaux, le plus simple** : copier des fichiers `.mid` sur une carte microSD (dossier `MIDI`)
et l'insérer dans le lecteur microSD du boîtier ([guide du module](docs/fr/Guide_module_SD.pdf)). On peut aussi les
mettre dans la mémoire interne : [Installation § 7](docs/fr/INSTALLATION.md#7-mémoire-midi-facultatif).

## Le prototype

<p align="center">
  <img src="docs/photos/3574.jpg" alt="Le boîtier ouvert, accueil à l'écran" width="32%">
  <img src="docs/photos/3575.jpg" alt="Tableau MIDI PRO : faders ontime et enveloppe, interrupteurs LIVE / PRESET et TOUTES / INDIVIDUEL" width="58%">
</p>

*Le prototype en essai, bobines débranchées : version 1.8.164, 4 bobines en service ; accueil, puis tableau MIDI PRO
pendant la lecture d'un morceau. Sur ces photos l'arrêt d'urgence physique n'était pas encore câblé (« E-STOP DÉSACTIVÉ »
en haut de l'écran) ; il est activé dans les sources publiées.*

![Accueil, Transient, tableau MIDI PRO et bobines](docs/fr/images/apercu.png)

*Images produites par la simulation de l'interface (`test/apercu.py`) : les polices réelles de l'écran diffèrent un peu.*

---

> [!WARNING]
> **Une bobine Tesla peut tuer.** Ce projet commande des appareils à haute tension et à fort courant.
> Il est fourni sans aucune garantie (voir la licence). Le logiciel limite l'ontime et le duty, mais il ne
> remplace pas un **arrêt d'urgence physique qui coupe l'énergie**. Faites tous les essais
> **bobines débranchées**, à l'oscilloscope ou avec des LED, avant de brancher une bobine.
> Lisez [`docs/fr/SECURITE.md`](docs/fr/SECURITE.md).

## Ce que fait le boîtier

- **6 sorties** fibre optique (4 ou 6 bobines en service, au choix), chaque bobine reliée à la sortie
  de son choix.
- **Un profil de limites par bobine** : ontime min et max, offtime min, duty max, nombre de voix, canaux MIDI.
- **Armement bobine par bobine** (appui long) ; à l'allumage tout est désarmé et l'ontime vaut 0.
- **Transient** : ontime, fréquence (1 à 1000 Hz), cycles par salve, pause entre salves.
- **MIDI en direct** par USB (avec le logiciel PC) ou par prise **DIN** : matrice canaux → bobines,
  enveloppes par instrument, enveloppes personnelles PERSO 1 à 6, tableau **SIMPLE** ou **PRO**, ontime par bobine.
- **Notes réparties sur les bobines** : le morceau est décomposé note par note et chaque note part vers
  une bobine (registres grave / médium / aigu, ou notes données à la main sur la grille du tableau PRO ;
  voir [Notes réparties sur les bobines](#notes-réparties-sur-les-bobines) plus bas).
- **Mode QCW** : une bobine QCW pilotée sur deux sorties, l'ontime du driver et le PWM de rampe du buck
  (voir [Mode QCW](#mode-qcw) plus bas).
- **Lecteur de fichiers MIDI** en mémoire interne (environ 2,4 Mo) et sur carte microSD : liste A–Z, playlist, boucle, aléatoire,
  réglages par morceau (canaux, pistes), barre de progression tactile.
- **Page web** par Wi-Fi : réseau `THUNDER-LINK` pour un téléphone (portail captif), ou rejoindre la box
  de la maison pour un PC fixe. On y règle et on y surveille ; **on ne peut pas y armer**.
- **Logiciel PC `ThunderLink.exe`** (Windows) : crée la sortie MIDI « Thunder Link » pour votre logiciel
  de musique et l'envoie à la carte par USB ; bouton **METTRE À JOUR LE BOÎTIER** (sauvegarde des
  réglages, écriture, relecture) et installation complète d'une carte neuve.
- **Aide à l'écran** : schémas de câblage dessinés à partir des broches du programme, et manuel.

## Notes réparties sur les bobines

Nouveau en **1.9.175**. Thunder Link **décompose le fichier MIDI note par note et répartit les notes sur
plusieurs bobines** : un accord joué par un seul instrument peut sonner sur trois bobines à la fois, une note
chacune, au lieu d'arriver en entier sur la même bobine.

- **Registres** (PARAMÈTRES > BOBINES, colonne REGISTRE) : chaque bobine reçoit un registre, TOUS, GRAVE, MÉDIUM
  ou AIGU. Quand un canal va à plusieurs bobines, chaque note part vers **une seule** bobine de son registre (la
  moins occupée). Les frontières entre grave, médium et aigu se calent sur la note la plus grave et la plus aiguë
  du morceau. Seules les bobines armées reçoivent des notes. Tout à TOUS : chaque bobine du canal joue tout.
- **Grille des notes du tableau PRO** (page MIDI) : une ligne par note ; les notes jouées défilent à la couleur de
  la bobine qui les joue (rayures si plusieurs). On glisse le doigt pour choisir des notes, puis on touche la fiche
  d'une bobine pour les lui donner : elles passent avant les registres. Toucher encore la même bobine les remet
  en AUTO.

<p align="center">
  <img src="docs/fr/images/midi_pro.png" alt="Tableau MIDI PRO : fiches des bobines en haut, fader ONTIME, grille des notes de C2 à B5 avec les notes données aux bobines en couleur, et une note qui défile à la couleur de la bobine 2" width="70%">
</p>

## Mode QCW

Nouveau en **1.9**. Une bobine **QCW** (Quasi Continuous Wave, bobine à rampe : éclairs longs et droits, façon
« épée ») ne se commande pas par de courtes impulsions : pendant un tir de plusieurs millisecondes, le driver reste
en marche et la tension du pont monte en rampe grâce à un **buck** (abaisseur) placé devant lui. Thunder Link
pilote les deux à la fois. La forme du tir et ses valeurs reprennent le générateur de rampe QCW de **Finn Hammer**
(`QCW_ramp_generator.ino`, 2019), réécrit pour l'ESP32.

<p align="center">
  <img src="docs/photos/1.jpg" alt="Essai avec la bobine QCW de Marco Lab, commandée par Thunder Link en mode QCW : longue décharge ramifiée au-dessus du tore" height="460">
  <img src="docs/photos/3638.jpg" alt="L'interface de pilotage des bobines QCW sur le boîtier Thunder Link : forme du tir, faders WICK, ONTIME, AMPLITUDE, DESCENTE, TIRS/S, bobine QCW armée" height="300">
</p>

*Essai avec la bobine QCW de **Marco Lab**, et l'interface de pilotage QCW sur le boîtier pendant les essais (version de développement
1.8.172+ : la ligne de diagnostic « TIRS … » a été retirée depuis ; arrêt d'urgence physique pas encore câblé sur ce
prototype, « E-STOP DÉSACTIVÉ »).*

**▶ [Vidéo de l'essai avec la bobine QCW de Marco Lab (YouTube)](https://youtu.be/UjSodGeG3q0)**

<p align="center">
  <img src="docs/fr/images/qcw.png" alt="Page QCW : forme du tir (buck en orange, ontime en dessous), cinq faders WICK, ONTIME, AMPLITUDE, DESCENTE, TIRS/S, bouton TIR et branchements" width="70%">
</p>

**Mise en service** : PARAMÈTRES > MODE > **QCW**, toutes les bobines désarmées (le choix est enregistré).
La bobine 2 devient la QCW et la tuile MIDI de l'accueil devient **QCW**.

| Sortie (par défaut) | Signal | Vers |
|---|---|---|
| Sortie 2 (GPIO19), bobine 2 | **Ontime** : haut pendant tout le tir | Validation du driver (par exemple UD2.7), par fibre |
| Sortie 3 (GPIO21), bobine 3 | **PWM du buck**, 31,25 kHz, rapport cyclique = niveau de la rampe | Commande du buck, **à filtrer côté buck** (comme le montage de Finn Hammer) |

La bobine 3 ne s'arme plus (« BUCK QCW » sous elle) ; les autres bobines restent normales. Les deux sorties
suivent PARAMÈTRES > BOBINES > SORTIE, et la page QCW affiche à droite la sortie et le GPIO de l'ontime et du buck.

**Un tir** (dessiné en haut de la page, buck en orange, ontime en dessous) :

1. le buck part au niveau **WICK** pendant 2 ms (amorce de l'arc) ;
2. l'ontime passe à l'état haut 1 ms après le début du tir ;
3. le buck monte en rampe de WICK à WICK + AMPLITUDE (**montée**) ;
4. puis redescend à 0 (**descente**) ;
5. l'ontime retombe 1 ms après la fin de la descente.

**Les cinq faders**

| Fader | Rôle | Plage |
|---|---|---|
| WICK | Niveau du buck avant la rampe | 1 à 50 / 255 (affiché en % du PWM) |
| ONTIME | Durée du tir (WICK + montée + descente) | 3 à 23,6 ms, par pas de 0,2 ms |
| AMPLITUDE | Hauteur de la rampe au-dessus du WICK | crête WICK + AMPLITUDE au plus 253 / 255 ; **0 à l'allumage** |
| DESCENTE | Durée de la descente en % de la montée | 5 à 100 %, par pas de 5 ; 20 % au départ, comme chez Finn Hammer |
| TIRS/S | Cadence en marche | 1 à 25 tirs par seconde |

DESCENTE change le partage entre montée et descente, pas l'ontime : la montée s'ajuste pour que le tir garde la
durée réglée par ONTIME. La page affiche aussi la **crête** du buck et le **duty** (ontime × cadence).

**Jouer** : appui long sur la bobine QCW pour l'armer, puis **TIR** pour un seul tir, ou le **triangle** pour tirer
TIRS/S fois par seconde. La QCW ne reçoit que ses tirs : ni Transient ni MIDI sur ses deux sorties.

**Protections propres au mode QCW** (`src/Config.h`, `src/engine/Qcw.h`) :

- plafonds vérifiés au départ de chaque tir : ontime **23,6 ms**, montée **18 ms**, crête **253 / 255**,
  WICK **50 / 255**, au moins **40 ms** entre deux tirs (25 par seconde) ;
- les **profils des bobines ne s'appliquent pas** à la QCW (leur plafond de 1000 µs reste celui des autres bobines) :
  choisir WICK, AMPLITUDE et ONTIME d'après son buck et son pont, en commençant bas ;
- désarmer, ou toute cause d'arrêt (arrêt d'urgence, écran perdu…), coupe **les deux sorties aussitôt, même en plein
  tir** ;
- le PWM du buck part par morceaux d'environ 2 ms, remis tant que la bobine est armée : si le programme s'arrête,
  le buck retombe à 0 au plus tard à la fin du morceau ; un tir qui ne se termine pas est arrêté par un filet de
  sécurité (broches à 0) 20 ms après sa fin la plus tardive possible.

Essayé avec la bobine QCW de Marco Lab et son buck, fader DESCENTE compris : ça marche bien.

## État du projet

Version **1.9**, avec le mode QCW (ci-dessus). Thunder Link a été **essayé sur une bobine Tesla en marche** et tout fonctionne : profils,
assignation des canaux depuis les morceaux, mode Transient, enveloppes. Essai à 1,30 m des éclairs, sans aucun
problème, avec un bon blindage du boîtier (vidéo bientôt sur YouTube).

Mode QCW essayé avec la bobine QCW de Marco Lab et son buck.

Essayé aussi sur la carte : enregistrement des profils, MIDI depuis le PC, lecteur de la mémoire interne,
tableau MIDI PRO et enveloppes PERSO, page web (téléphone et PC fixe par la box), mise à jour et installation
par `ThunderLink.exe`, lecteur sur **carte microSD**, sorties contrôlées à l'oscilloscope.

Pas encore fait ou pas encore essayé :

| Sujet | État |
|---|---|
| Notes réparties sur les bobines (registres, grille du tableau PRO) | Essayé en simulation, **pas encore sur une carte** |
| Arrêt d'urgence physique (GPIO34) | Activé dans ces sources, **pas encore essayé** sur une carte |
| Fichier d'écran Nextion propre au projet | Pas encore fait : on utilise celui de Syntherrupter |

## Matériel

| Élément | Modèle utilisé |
|---|---|
| Carte | ESP32 DevKit (ESP32-WROOM, ESP32-D0WD-V3, **4 Mo** de flash, USB CP2102) |
| Écran | Nextion **NX8048P070_011R** (7 pouces, 800 × 480, tactile résistif) |
| Sorties | 6 émetteurs fibre optique (HFBR-1414 ou IF-E96) par transistor NPN |
| MIDI DIN | Optocoupleur 6N138 |
| Arrêt d'urgence | Bouton coup de poing à **deux contacts NF** |
| Alimentation | 5 V 2 A |

Broches : sorties **18, 19, 21, 22, 23, 27** · écran **16** (RX) / **17** (TX) · MIDI DIN **32** ·
arrêt d'urgence **34** · microSD 14, 13, 35, 4. Tout est dans [`src/Config.h`](src/Config.h)
et dans les plans de câblage.

## Documentation

| Document | Contenu |
|---|---|
| [Bien démarrer](docs/fr/DEMARRAGE.md) | Pas à pas avec `ThunderLink.exe`, sans compiler : flash, écran, câblage, premiers essais |
| [Installation](docs/fr/INSTALLATION.md) | Matériel, câblage, écran Nextion, compilation, flash, mémoire MIDI |
| [Utilisation](docs/fr/UTILISATION.md) | Premiers pas, pages de l'écran, modes, page web, arrêts |
| [Logiciel PC](docs/fr/LOGICIEL_PC.md) | Pont MIDI et mise à jour du boîtier (`pont/`) |
| [Sécurité](docs/fr/SECURITE.md) | Protections du programme et ce qu'elles ne font pas |
| [Développement](docs/fr/DEVELOPPEMENT.md) | Architecture, simulation sur PC, numéro de version, guides PDF |
| [Plans de câblage (PDF)](docs/fr/Plans_de_cablage.pdf) | Six plans : ensemble, sorties, écran, MIDI, arrêt d'urgence, microSD |
| [Guide de l'arrêt d'urgence (PDF)](docs/fr/Guide_arret_urgence.pdf) | Câblage, contrôle au multimètre, essais |
| [Guide de l'interface (PDF)](docs/fr/Guide_interface.pdf) | Chaque page de l'écran, annotée |
| [Guide du module microSD (PDF)](docs/fr/Guide_module_SD.pdf) | Câblage et contrôle du module microSD du lecteur |

## Compiler soi-même

1. Câbler selon [`docs/fr/Plans_de_cablage.pdf`](docs/fr/Plans_de_cablage.pdf), **sans bobine**.
2. Charger le fichier d'écran de Syntherrupter v4.3.0-beta.4 sur le Nextion (carte microSD de l'écran).
3. Compiler et flasher avec arduino-cli (**core esp32 3.3.0** ; la 4.0.0 ne compile pas) :
   ```
   python tools/version.py
   arduino-cli compile --fqbn esp32:esp32:esp32 --upload -p COM3 .
   ```
4. Facultatif : fabriquer la mémoire MIDI avec vos fichiers (`tools/midi_memoire.py`) et l'écrire à `0x1A0000`.
5. Câbler et essayer l'arrêt d'urgence ([guide](docs/fr/Guide_arret_urgence.pdf)) avant toute bobine.

Le détail, les variantes et les pièges sont dans [`docs/fr/INSTALLATION.md`](docs/fr/INSTALLATION.md).

## Organisation du dépôt

```
thunderlink.ino     croquis Arduino (coeur 1 : signal ; coeur 0 : écran, web, surveillance)
partitions.csv      table de partitions (programme, réglages, mémoire MIDI)
src/                programme du boîtier
  engine/             moteur d'impulsions, synthèse MIDI, limiteur, tirs QCW
  safety/             armement, arrêts, surveillances
  ui/                 interface dessinée sur l'écran Nextion, aide à l'écran
  player/             lecteur de fichiers MIDI
  net/                Wi-Fi et page web
  config/             profils et réglages en flash
  hal/                sorties RMT, entrée MIDI DIN
pont/               logiciel PC (Python) : pont MIDI, mise à jour du boîtier
test/               simulation sur PC (g++, clang++ ou zig)
tools/              numéro de version, fabrication de la mémoire MIDI
docs/               documentation et générateurs des guides PDF
proto/              banc de mesure de l'écran
```

## Licence

[Mozilla Public License 2.0](LICENSE). Crédits et composants tiers : [`docs/fr/NOTICE.md`](docs/fr/NOTICE.md).

Thunder Link par **@CreatyBin**, à partir de [Syntherrupter](https://github.com/MMMZZZZ/Syntherrupter)
de Max Zuidberg. Mode QCW d'après le générateur de rampe de Finn Hammer.
