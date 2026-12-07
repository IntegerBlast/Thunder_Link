# Installation

Du matériel nu au boîtier qui démarre. **Tout se fait bobines débranchées.**

1. [Matériel](#1-matériel)
2. [Câblage](#2-câblage)
3. [Écran Nextion](#3-écran-nextion)
4. [Logiciels à installer](#4-logiciels-à-installer)
5. [Compiler](#5-compiler)
6. [Flasher la carte](#6-flasher-la-carte)
7. [Mémoire MIDI (facultatif)](#7-mémoire-midi-facultatif)
8. [Premier démarrage](#8-premier-démarrage)
9. [Dépannage](#9-dépannage)

---

## 1. Matériel

| Élément | Modèle utilisé | Remarques |
|---|---|---|
| Carte ESP32 | DevKit ESP32-WROOM (ESP32-D0WD-V3) | **4 Mo de flash minimum** (la table de partitions les occupe tous) ; USB par CP2102 |
| Écran | Nextion NX8048P070_011R | 7 pouces, 800 × 480, tactile résistif |
| Sorties | 6 × transistor NPN (BC337, 2N2222) + émetteur fibre (HFBR-1414 ou IF-E96) | Une voie par bobine |
| Entrée MIDI DIN | Optocoupleur 6N138, diode 1N4148, résistances | Facultatif |
| Arrêt d'urgence | Bouton coup de poing à **deux contacts NF** | Le premier informe l'ESP32, le second coupe le 5 V des émetteurs |
| Alimentation | 5 V 2 A | L'écran 7 pouces consomme trop pour l'USB du PC |
| Module microSD | Module SPI 3,3 V, 2 × 10 k | Facultatif : lecteur de fichiers MIDI sur carte (voir `Guide_module_SD.pdf`) |

## 2. Câblage

[![Vue d'ensemble du câblage](images/cablage.png)](Plans_de_cablage.pdf)

Les plans complets sont dans [`Plans_de_cablage.pdf`](Plans_de_cablage.pdf) (six plans) et, pour l'arrêt
d'urgence, dans [`Guide_arret_urgence.pdf`](Guide_arret_urgence.pdf). Les mêmes schémas s'affichent sur
l'écran : PARAMÈTRES > CÂBLAGE. Les broches viennent de [`src/Config.h`](../../src/Config.h).

| Fonction | Broche ESP32 |
|---|---|
| Sorties 1 à 6 | GPIO 18, 19, 21, 22, 23, 27 |
| Écran Nextion | GPIO 17 (TX) → RX de l'écran, GPIO 16 (RX) ← TX de l'écran |
| MIDI DIN (sortie du 6N138) | GPIO 32 |
| Arrêt d'urgence | GPIO 34 |
| microSD (lecteur) | SCK 14, MOSI 13, MISO 35, CS 4 |

Règles à respecter :

- Les signaux de l'ESP32 sont en **3,3 V** : jamais de 5 V sur une broche GPIO. Toutes les masses sont reliées.
- **Sorties** : GPIO → 1 kΩ → base du transistor, et **10 kΩ entre base et masse** (LED éteinte au démarrage
  et pendant un flash). Collecteur → LED de l'émetteur → résistance → +5 V. Niveau haut = LED allumée = impulsion.
  Résistance de LED : 47 Ω pour un HFBR-1414 (60 mA), 100 Ω pour un IF-E96 (30 mA).
- **Le +5 V des émetteurs passe par le second contact de l'arrêt d'urgence.**
- **Arrêt d'urgence** : 3,3 V → contact NF n°1 → 1 kΩ → GPIO34, avec 10 kΩ et 100 nF vers la masse.
  Fermé = marche ; ouvert ou fil coupé = arrêt. GPIO 34 et 35 n'ont pas de tirage interne.
- **Écran** : fils croisés (TX vers RX). Alimentation **5 V 2 A** à part, pas le 5 V de l'ESP32 alimenté par l'USB du PC ;
  elle peut aussi alimenter l'ESP32 par sa broche 5V/VIN (le câble USB peut rester branché).
- **MIDI DIN** : broche 4 de la prise → 220 Ω → anode (2) du 6N138 ; broche 5 → cathode (3) ; 1N4148 en inverse
  entre 2 et 3. Sortie (6) → GPIO32 avec 1 kΩ vers 3,3 V ; broche 7 → 4,7 kΩ vers la masse ; VCC (8) en 3,3 V ;
  100 nF entre 8 et 5.

Avant toute bobine : oscilloscope sur le collecteur de chaque transistor, page TRANSIENT, ontime 10 µs. On doit
voir des impulsions de la bonne largeur sur la bonne voie, et rien à la mise sous tension ni pendant un flash.

## 3. Écran Nextion

Le programme dessine toute l'interface lui-même, mais il s'appuie sur les polices d'un fichier d'écran
existant : celui de **Syntherrupter v4.3.0-beta.4** (licence MPL-2.0). Un fichier d'écran propre à Thunder Link
n'est pas encore fait.

1. Télécharger `Syntherrupter_Firmwares_v4.3.0-beta.4.zip` depuis
   <https://github.com/MMMZZZZ/Syntherrupter/releases/tag/v4.3.0-beta.4>.
2. En extraire **`Syntherrupter_Nextion_NX8048P070_011.tft`** (pour un NX8048P070_011R).
3. Le copier **seul** sur une carte microSD formatée en FAT32.
4. Écran hors tension : insérer la carte, mettre sous tension, attendre la fin de la mise à jour affichée.
5. Couper, retirer la carte, remettre sous tension.

Seul le NX8048P070_011R a été essayé. Les autres écrans 800 × 480 (5 ou 7 pouces) ont un fichier dans le même
zip, mais ils n'ont pas été essayés.

## 4. Logiciels à installer

- **Pilote USB CP210x** de Silicon Labs (sinon la carte n'apparaît pas comme port COM) :
  <https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers>
- **arduino-cli** (<https://arduino.github.io/arduino-cli/>) ou **Arduino IDE 2**, avec le core **esp32**
  d'Espressif, **version 3.3.0**. La 4.0.0 ne compile pas le projet
  (`'PERIPH_RMT_MODULE' was not declared` dans `src/hal/RMTOut.cpp`).
  ```
  arduino-cli core update-index --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
  arduino-cli core install esp32:esp32@3.3.0 --additional-urls https://espressif.github.io/arduino-esp32/package_esp32_index.json
  ```
- **Python 3** (3.12 utilisé) pour le numéro de version, la mémoire MIDI, le logiciel PC et la simulation.
- **Git**, pour récupérer les sources et calculer le numéro de version.

Aucune bibliothèque Arduino supplémentaire : tout vient du core esp32 (WiFi, Preferences, DNSServer, ESPmDNS…).

## 5. Compiler

Arduino exige que le dossier porte le nom du croquis : cloner dans un dossier **`thunderlink`**.

```
git clone https://github.com/IntegerBlast/Thunder_Link.git thunderlink
cd thunderlink
python tools/version.py
arduino-cli compile --fqbn esp32:esp32:esp32 --output-dir build .
```

- `tools/version.py` écrit `src/Version.h` (numéro affiché à l'écran, sur la page web et dans les guides).
  À relancer avant chaque compilation ; sans lui, la version affichée se termine par `.0`.
- `partitions.csv`, à côté du croquis, est pris automatiquement par le core esp32. Il réserve :

| Partition | Adresse | Taille | Contenu |
|---|---|---|---|
| nvs | 0x9000 | 20 Ko | Wi-Fi (mode, box) |
| otadata | 0xE000 | 8 Ko | Sélecteur de démarrage |
| app0 | 0x10000 | 1,5 Mo | Programme |
| synthcfg | 0x190000 | 64 Ko | Réglages (profils, bobines, canaux, enveloppes…) |
| midi | 0x1A0000 | 2,375 Mo | Mémoire MIDI |

- Avec **Arduino IDE 2** : ouvrir `thunderlink.ino`, carte « ESP32 Dev Module », taille de flash 4 Mo, puis
  Téléverser. Lancer `python tools/version.py` avant.

### Essais sans bouton d'arrêt d'urgence

Dans ces sources l'arrêt d'urgence physique est **activé** (`#define ESTOP_FITTED 1` dans `src/Config.h`) :
sans bouton câblé, le boîtier reste bloqué sur « E-STOP OUVERT », c'est voulu. Pour un essai sur table **sans
aucune bobine**, `ESTOP_FITTED 0` l'ignore ; l'écran affiche alors « E-STOP DÉSACTIVÉ » en permanence.
Remettre 1 avant de brancher une bobine.

## 6. Flasher la carte

Fermer tout logiciel qui tient le port COM (Thunder Link, moniteur série) avant de flasher.

**Carte neuve, avec arduino-cli** : écrit le chargeur, la table de partitions, le sélecteur de démarrage et le
programme.
```
arduino-cli upload --fqbn esp32:esp32:esp32 -p COM3 --input-dir build .
```
(remplacer `COM3` par le port de la carte : `arduino-cli board list`).

**Avec le logiciel PC** : `ThunderLink.exe` sait mettre à jour le programme seul en gardant réglages et mémoire
MIDI, et installer une carte neuve. Voir [`LOGICIEL_PC.md`](LOGICIEL_PC.md).

**À la main, avec esptool** (mise à jour du programme seul, réglages et mémoire MIDI gardés) :
```
esptool --chip esp32 --port COM3 write-flash 0x10000 build/thunderlink.ino.bin
```
N'écrire le programme seul que sur une carte qui a déjà **cette** table de partitions.

## 7. Mémoire MIDI (facultatif)

> **Le plus simple pour ajouter des morceaux** : copier les fichiers `.mid` sur une carte microSD FAT32 (dossier `MIDI`)
> et l'insérer dans le module microSD du boîtier (voir `Guide_module_SD.pdf`). Cette section ne sert qu'à
> remplir la mémoire interne.

Le lecteur joue des fichiers `.mid` rangés dans la partition `midi` (2,375 Mo, 200 titres au plus).
Aucun fichier MIDI n'est fourni : utilisez les vôtres.

```
python tools/midi_memoire.py "C:/chemin/vers/mes fichiers midi"
esptool --chip esp32 --port COM3 --baud 230400 write-flash 0x1A0000 firmware/midi_memoire.bin
```

- Les sous-dossiers sont parcourus. Chaque fichier est relu par le code du lecteur ; les fichiers illisibles
  ou en double sont écartés.
- `--sans NOM.mid` écarte un fichier ; `tools/midi_ecartes.txt` liste les fichiers toujours écartés.
- `--garder LISTE.txt` ne garde que les titres d'une liste (`firmware/midi_memoire.txt` retouchée à la main).
- Le programme et les réglages ne sont pas touchés. Format : [`src/player/MidiPack.h`](../../src/player/MidiPack.h).

Sans mémoire MIDI, le lecteur est simplement vide.

## 8. Premier démarrage

- Tout est **désarmé** et l'ontime vaut **0**. Les réglages partent du profil « Prudent ».
- Le bandeau en haut doit indiquer **PRÊT**. En rouge : un arrêt (voir [`UTILISATION.md`](UTILISATION.md#arrêts)).
- Faire les essais de la page 3 de [`Guide_arret_urgence.pdf`](Guide_arret_urgence.pdf) : bouton enfoncé, fil
  débranché, acquittement, réarmement.
- Choisir un profil pour chaque bobine (PARAMÈTRES > BOBINES), puis contrôler les sorties à l'oscilloscope.

## 9. Dépannage

| Symptôme | Piste |
|---|---|
| Aucun port COM « Silicon Labs » | Câble USB de charge seule (essayer un câble data), autre port USB, pilote CP210x |
| esptool : flash muette, identifiant `ff`/`ffff` | Sur une carte, la mémoire ne répondait que si **GPIO12 était à la masse** au démarrage (GPIO12 choisit la tension de la flash) : essayer un fil GPIO12 – GND |
| Écran muet après un flash | Une fois, l'écran est resté muet jusqu'à une coupure complète de l'alimentation : essayer d'abord un reset de l'ESP32, puis couper tout |
| « ÉCRAN PERDU » | Fils TX/RX inversés ou mal serrés, écran non alimenté, mauvais fichier d'écran |
| « E-STOP OUVERT » au démarrage | Bouton non câblé ou enfoncé, fil coupé ; voir [Essais sans bouton](#essais-sans-bouton-darrêt-durgence) |
| Rien reçu en DIN (compteur DIN à 0 sur la page MIDI) | Inverser les broches 4 et 5 de la prise DIN |
| La carte redémarre en ouvrant le port COM | Un logiciel active la ligne RTS ; le logiciel PC de Thunder Link ne l'active jamais |
