# Bien démarrer avec ThunderLink.exe

Ce guide va du matériel en carton jusqu'à une première note jouée sur une bobine, **sans rien compiler** :
tout passe par `ThunderLink.exe`, fourni tout prêt dans les Releases. Il faut un PC sous **Windows**.

Les libellés de l'écran et du logiciel sont donnés en français, avec entre parenthèses le libellé de la
version anglaise publiée (par exemple **METTRE À JOUR LE BOÎTIER** (*UPDATE THE INTERRUPTER*)).

> **Une bobine Tesla peut tuer.** Les étapes 1 à 9 se font **sans aucune bobine branchée**. On ne branche une
> bobine qu'à l'étape 11, après avoir câblé et essayé l'arrêt d'urgence. Lire aussi [`SECURITE.md`](SECURITE.md).

## Les étapes

1. [Réunir le matériel](#1-réunir-le-matériel)
2. [Télécharger ThunderLink.exe](#2-télécharger-thunderlinkexe)
3. [Brancher la carte ESP32 au PC](#3-brancher-la-carte-esp32-au-pc)
4. [Installer le programme sur la carte](#4-installer-le-programme-sur-la-carte)
5. [Préparer l'écran Nextion](#5-préparer-lécran-nextion)
6. [Câbler, hors tension](#6-câbler-hors-tension)
7. [Première mise sous tension](#7-première-mise-sous-tension)
8. [Essayer l'arrêt d'urgence](#8-essayer-larrêt-durgence)
9. [Régler les bobines et contrôler les sorties](#9-régler-les-bobines-et-contrôler-les-sorties)
10. [Jouer du MIDI depuis le PC](#10-jouer-du-midi-depuis-le-pc)
11. [Brancher une bobine](#11-brancher-une-bobine)
12. [Plus tard : mettre à jour](#12-plus-tard--mettre-à-jour)

---

## 1. Réunir le matériel

| Élément | Modèle | Pour quoi |
|---|---|---|
| Carte ESP32 | DevKit ESP32-WROOM, **4 Mo de flash**, USB CP2102 | Le cerveau du boîtier |
| Écran | Nextion **NX8048P070_011R** (7 pouces) | Toute l'interface |
| Alimentation | **5 V 2 A** | L'écran consomme trop pour l'USB du PC |
| Sorties | 1 à 6 × transistor NPN (BC337 ou 2N2222) + émetteur fibre (HFBR-1414 ou IF-E96), résistances | Une voie par bobine |
| Arrêt d'urgence | Bouton coup de poing à **deux contacts NF**, résistances 1 kΩ et 10 kΩ, condensateur 100 nF | **Obligatoire** |
| Câble USB | Câble **de données** (pas un câble de charge seule) | Flasher et jouer depuis le PC |
| Carte microSD | FAT32 | Charger le fichier de l'écran (étape 5) |

Facultatif : prise MIDI DIN (optocoupleur 6N138), module microSD pour le lecteur de fichiers MIDI.
Les valeurs et les schémas sont dans [`Plans_de_cablage.pdf`](Plans_de_cablage.pdf).

## 2. Télécharger ThunderLink.exe

1. Ouvrir la page des [Releases](https://github.com/IntegerBlast/Thunder_Link/releases/latest) du dépôt.
2. Télécharger **`ThunderLink.exe`** (dans « Assets »).
3. Le ranger où vous voulez : il n'y a **rien à installer**, il se lance directement.

L'exe contient le programme du boîtier de sa version et une mémoire MIDI de **12 morceaux du domaine public**.

## 3. Brancher la carte ESP32 au PC

1. Brancher **la carte seule** (rien de câblé dessus) au PC avec le câble USB.
2. Ouvrir le **Gestionnaire de périphériques** de Windows, rubrique « Ports (COM et LPT) » : une ligne
   **« Silicon Labs CP210x … (COMx) »** doit apparaître. Noter le numéro **COMx**.
3. Rien n'apparaît ?
   - essayer un autre câble USB (beaucoup de câbles ne font que la charge) et un autre port USB ;
   - installer le **pilote CP210x** de Silicon Labs :
     <https://www.silabs.com/developer-tools/usb-to-uart-bridge-vcp-drivers>, puis rebrancher.

## 4. Installer le programme sur la carte

1. Fermer tout autre logiciel qui pourrait utiliser le port COM (moniteur série, Arduino…).
2. Lancer **`ThunderLink.exe`** et choisir le port **COMx** de la carte.
3. Cliquer **METTRE À JOUR LE BOÎTIER** (*UPDATE THE INTERRUPTER*).
4. À la question, répondre **Oui** (*Yes*) : la version fournie avec l'exe sera installée.
5. Sur une carte neuve, Thunder Link propose l'**installation complète** (*full installation*) : **accepter**.
   Il sauvegarde d'abord toute la carte, puis écrit et relit le programme, la table des partitions et la
   mémoire MIDI. Compter **environ 3 minutes**. **Ne pas débrancher la carte pendant l'écriture.**
6. À la fin, la carte redémarre toute seule.

Une sauvegarde de la carte est gardée dans `%APPDATA%\PontMIDI\sauvegardes`.

## 5. Préparer l'écran Nextion

À faire **une seule fois** : l'écran a besoin d'un fichier qui lui fournit ses polices.

1. Télécharger [`Syntherrupter_Firmwares_v4.3.0-beta.4.zip`](https://github.com/MMMZZZZ/Syntherrupter/releases/download/v4.3.0-beta.4/Syntherrupter_Firmwares_v4.3.0-beta.4.zip).
2. En extraire **`Syntherrupter_Nextion_NX8048P070_011.tft`**.
3. Le copier **seul** sur une carte microSD formatée en **FAT32**.
4. Écran **hors tension** : insérer la carte dans le lecteur de l'écran, puis l'alimenter en 5 V.
5. Attendre la fin de la mise à jour affichée à l'écran.
6. Couper l'alimentation, **retirer la carte microSD**.

## 6. Câbler, hors tension

Tout se câble **alimentation coupée, câble USB débranché, sans bobine**. Deux règles :
les signaux de l'ESP32 sont en **3,3 V** (jamais de 5 V sur une broche GPIO), et **toutes les masses sont reliées**.

[![Vue d'ensemble du câblage](images/cablage.png)](Plans_de_cablage.pdf)

Dans l'ordre, en suivant [`Plans_de_cablage.pdf`](Plans_de_cablage.pdf) :

1. **Alimentation et écran** (page 3 du PDF) : alimentation 5 V 2 A vers le +5V et le GND de l'écran et vers la
   broche **5V/VIN** et un **GND** de l'ESP32. Fils de données **croisés** : GPIO17 de l'ESP32 → RX de l'écran
   (fil jaune), GPIO16 ← TX de l'écran (fil bleu).
2. **Arrêt d'urgence** (page 5, et [`Guide_arret_urgence.pdf`](Guide_arret_urgence.pdf)) : 3V3 → contact NF n°1
   du bouton → 1 kΩ → **GPIO34**, avec 10 kΩ et 100 nF de GPIO34 vers GND. Le contact NF n°2 coupe le +5 V des
   émetteurs fibre. Sans ce câblage, l'écran reste bloqué sur « E-STOP OUVERT » : c'est voulu.
3. **Sorties** (page 2) : pour chaque bobine, GPIO → 1 kΩ → base du transistor, 10 kΩ entre base et masse ;
   collecteur → LED de l'émetteur fibre → résistance (47 Ω pour un HFBR-1414, 100 Ω pour un IF-E96) → +5 V des
   émetteurs. Sorties 1 à 6 : **GPIO 18, 19, 21, 22, 23, 27**.
4. Facultatif : prise MIDI DIN (page 4) et module microSD (page 6, [`Guide_module_SD.pdf`](Guide_module_SD.pdf)).

Les mêmes schémas s'affichent sur l'écran : **PARAMÈTRES > CÂBLAGE** (*SETTINGS > WIRING*).

## 7. Première mise sous tension

Toujours **sans bobine**. Mettre l'alimentation 5 V ; le câble USB peut rester branché.

- À l'allumage, **toutes les bobines sont désarmées** et l'ontime vaut **0**.
- Le bandeau du haut doit afficher **PRÊT** (*READY*).

| Ce que montre l'écran | Que faire |
|---|---|
| **PRÊT** (*READY*) | Tout va bien, passer à l'étape 8 |
| **E-STOP OUVERT** (*E-STOP OPEN*) | Bouton enfoncé, pas câblé ou fil coupé : revoir l'étape 6.2 |
| **ÉCRAN PERDU** (*SCREEN LOST*) | Fils TX/RX inversés ou mal serrés, écran non alimenté |
| Écran noir ou muet | Fichier d'écran de l'étape 5 absent ; essayer aussi un reset de l'ESP32, puis une coupure complète |

Un message en rouge s'**acquitte** en le touchant, une fois la cause supprimée.

## 8. Essayer l'arrêt d'urgence

Avant toute bobine, faire les essais de la page 3 de [`Guide_arret_urgence.pdf`](Guide_arret_urgence.pdf) :

1. Bouton relâché : bandeau **PRÊT**. Armer une bobine (étape 9), lancer Transient à 10 µs.
2. **Enfoncer le bouton** : bandeau rouge « E-STOP OUVERT », toutes les bobines désarmées, plus aucune impulsion.
3. Bouton enfoncé : armer est refusé (« Cause encore présente » (*Cause still present*)).
4. Relâcher, toucher le bandeau rouge pour acquitter, réarmer, relancer : **rien ne repart seul**.
5. Débrancher le fil de GPIO34 en marche : même arrêt.
6. Contact n°2 : bouton enfoncé, plus de lumière dans les fibres.

## 9. Régler les bobines et contrôler les sorties

1. **PARAMÈTRES > BOBINES** (*SETTINGS > COILS*) : pour chaque bobine, choisir un **profil** (il fixe ses
   limites : ontime max, duty max…) et vérifier sa **SORTIE** (*OUTPUT*), la sortie physique où elle est câblée.
   Le profil de départ « Prudent » (*Careful*) est volontairement bas. Toutes les bobines doivent être désarmées pour enregistrer.
2. Revenir à l'accueil, ouvrir **TRANSIENT**.
3. **Armer** une bobine : **maintenir son numéro 0,8 s** (une barre jaune se remplit ; vert plein = armée).
   Un appui court la désarme.
4. Régler l'**ontime à 10 µs** et une fréquence basse, puis toucher le **triangle vert**.
5. Contrôler à l'**oscilloscope** (ou avec une LED) sur le collecteur de chaque transistor : des impulsions de la
   bonne largeur, sur la bonne voie, et rien à la mise sous tension.
6. Toucher les **barres jaunes** pour arrêter.

## 10. Jouer du MIDI depuis le PC

1. Installer **loopMIDI** (gratuit pour un usage non commercial) :
   <https://www.tobias-erichsen.de/software/loopmidi.html>. Il fournit le pilote de la sortie MIDI virtuelle ;
   il n'a pas besoin d'être lancé ensuite.
2. Lancer **`ThunderLink.exe` avant** le logiciel de musique. Source : « Thunder Link (créé par le pont) »
   (*created by the bridge*) ; port : celui de la carte ; cliquer **CONNECTER** (*CONNECT*).
3. Dans le logiciel de musique, choisir la sortie MIDI **« Thunder Link »** (s'il était déjà ouvert, le relancer).
4. Sur le boîtier : page **MIDI**, armer les bobines, régler l'**ontime en %**, toucher le **triangle vert**.
5. Rien ne joue ? La page MIDI et la fenêtre de Thunder Link disent ce qui manque : aucun MIDI, pas lancé,
   pas armé, ontime à 0…

Sans PC : la page **LECTEUR** (*PLAYER*) joue les 12 morceaux installés (appui court sur un titre).

### Ajouter vos morceaux

Le plus simple : **une carte microSD**.

1. Câbler le module microSD (page 6 de [`Plans_de_cablage.pdf`](Plans_de_cablage.pdf),
   [`Guide_module_SD.pdf`](Guide_module_SD.pdf)).
2. Sur le PC, formater une carte microSD de 32 Go au plus en **FAT32**, créer un dossier **`MIDI`** à la racine
   et y copier vos fichiers **`.mid`** (formats 0 et 1 ; noms courts, sans accents de préférence).
3. Insérer la carte dans le module, ouvrir **LECTEUR** (*PLAYER*) : les titres de la carte (**SD**) suivent ceux
   de la mémoire (**MÉM** (*MEM*)). Si la liste ne les montre pas, toucher **CHERCHER** (*SEARCH*).

Autre possibilité, sans module microSD : écrire vos fichiers dans la mémoire interne du boîtier
([Installation § 7](INSTALLATION.md#7-mémoire-midi-facultatif), avec Python et esptool).

## 11. Brancher une bobine

Seulement quand tout est vrai :

1. arrêt d'urgence câblé et essais de l'étape 8 réussis (bouton, fil débranché, second contact) ;
2. un profil choisi pour chaque bobine, chaque bobine sur la bonne sortie ;
3. sorties contrôlées à l'étape 9 ;
4. boîtier **blindé**, éloigné des éclairs.

Premier essai en **Transient**, ontime **faible**, bouton coup de poing **à portée de main**. Le STOP de la page
web est un confort, pas une sécurité.

## 12. Plus tard : mettre à jour

1. Télécharger le nouveau `ThunderLink.exe` dans les Releases.
2. Bobines débranchées, cliquer **METTRE À JOUR LE BOÎTIER** (*UPDATE THE INTERRUPTER*), répondre **Oui** (*Yes*).
3. Seul le programme est réécrit : **réglages et mémoire MIDI sont gardés** (et sauvegardés avant).

## Pour aller plus loin

- [Utilisation](UTILISATION.md) : toutes les pages de l'écran, le mode QCW, la page web.
- [`Guide_interface.pdf`](Guide_interface.pdf) : chaque page de l'écran, annotée.
- [Logiciel PC](LOGICIEL_PC.md) et [Installation](INSTALLATION.md) (compiler soi-même, dépannage).
