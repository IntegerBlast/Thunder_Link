# Logiciel PC : pont MIDI et mise à jour du boîtier

Le dossier [`pont/`](../../pont) contient le logiciel Windows **Thunder Link** (`pont_midi.py`, construit en
`ThunderLink.exe`). Il fait deux choses :

- **Pont MIDI** : il crée une sortie MIDI « Thunder Link » que votre logiciel de musique voit comme un
  instrument, et envoie ses notes à la carte par USB. Il remplace Hairless MIDI et loopMIDI.
- **Mise à jour du boîtier** : écrit un nouveau programme en gardant réglages et mémoire MIDI, ou installe
  une carte neuve.

L'ESP32 classique ne peut pas être une interface MIDI USB (sa puce USB, la CP2102, n'est qu'un port série) :
d'où ce pont.

## Installer

### L'exe tout prêt

Télécharger `ThunderLink.exe` dans les Releases du dépôt : aucun installateur, il se lance directement.
Il contient le programme du boîtier de sa version et sait installer une carte neuve, avec une mémoire MIDI de 12 morceaux du domaine public.
Pour la sortie MIDI, installer aussi **loopMIDI** (<https://www.tobias-erichsen.de/software/loopmidi.html>,
gratuit pour un usage non commercial) : s'il manque, Thunder Link propose d'ouvrir cette page. Le flash du
boîtier, lui, n'a pas besoin de loopMIDI.

### Depuis les sources

```
pip install python-rtmidi pyserial esptool
python pont/pont_midi.py
```

La sortie MIDI virtuelle utilise le pilote **teVirtualMIDI** de Tobias Erichsen, installé avec **loopMIDI**
(<https://www.tobias-erichsen.de/software/loopmidi.html>, gratuit pour un usage non commercial). Installer
loopMIDI une fois ; il n'a pas besoin d'être lancé ensuite.

### Construire `ThunderLink.exe`

```
pip install pyinstaller python-rtmidi pyserial esptool
python pont/build.py --public     # exe à publier
python pont/build.py              # exe personnel
```

Pour l'exe des Releases, `python tools/construire_exe.py --cli <chemin d'arduino-cli>` fait tout : compilation
avec le core esp32 3.3.0 (sans chemins locaux dans le binaire), copie dans `firmware/`, `build.py --public`,
puis contrôle de l'exe (ni loopMIDI, ni nom d'utilisateur, mémoire MIDI publique seulement). La mémoire MIDI
publique (`firmware/midi_public.bin`) se fabrique avec `python tools/midi_public.py` : les titres de
`tools/midi_public.txt`, pris dans `firmware/midi_memoire.bin`. Résultat : `pont/dist/ThunderLink.exe`.

**`--public`** (exe à distribuer) : l'installateur de loopMIDI n'est **pas** inclus (l'exe donne le lien de
téléchargement), la mémoire MIDI installée sur une carte neuve est `firmware/midi_public.bin` (titres du domaine public),
ou **vide** si ce fichier manque, et
`build.py` refuse un programme compilé avec l'arrêt d'urgence désactivé (`ESTOP_FITTED 0`).

**Sans `--public`** (usage personnel) : `build.py` télécharge l'installateur officiel de loopMIDI 1.0.16.27 (empreinte SHA-256 vérifiée) et
l'embarque : si le pilote manque, l'exe propose de l'installer (signature de Tobias Erichsen vérifiée, droits
administrateur demandés). **Un exe ainsi construit contient cet installateur : ne pas le redistribuer sans
l'accord de son auteur.**

L'exe embarque aussi le programme du boîtier de sa version. Avant `build.py`, le dossier `firmware/` doit contenir :

| Fichier | D'où il vient |
|---|---|
| `Interrupteur_V2_thunderlink_<version>_app.bin` | `build/thunderlink.ino.bin` après compilation, renommé avec la version donnée par `python tools/version.py` |
| `partitions_avec_midi.bin` | `build/thunderlink.ino.partitions.bin` |
| `bootloader.bin` | `build/thunderlink.ino.bootloader.bin` |
| `boot_app0.bin` | Dans le core esp32 : `…/Arduino15/packages/esp32/hardware/esp32/<version>/tools/partitions/boot_app0.bin` |
| `midi_memoire.bin` | `python tools/midi_memoire.py <dossier>` (voir [Installation § 7](INSTALLATION.md#7-mémoire-midi-facultatif)) ; inutile avec `--public` |

`build.py` refuse de construire s'il en manque un. L'exe est copié dans `pont/dist/`, à la racine du projet
et dans `docs/ThunderLink.zip`.

## Jouer depuis le PC

1. Brancher la carte en USB.
2. Lancer Thunder Link **avant** le logiciel de musique. Source : « Thunder Link (créé par le pont) » ; port :
   celui de la carte (« Silicon Labs CP210x ») ; CONNECTER.
3. Dans le logiciel de musique, sortie MIDI = **« Thunder Link »**. S'il était déjà ouvert, le relancer pour
   qu'il voie la nouvelle sortie.
4. Sur le boîtier : page MIDI, bobines armées, ontime réglé, triangle vert. La fenêtre du pont indique ce qui
   manque : « aucune bobine armée », « pas lancé », « EN JEU »…

À savoir :

- La sortie « Thunder Link » est en écriture seule : aucun logiciel ne peut la lire, donc pas de boucle MIDI.
  Elle existe tant que le pont est connecté.
- Une entrée existante (clavier MIDI, port loopMIDI) peut aussi servir de source.
- Les lignes DTR et RTS ne sont jamais activées : connecter ou déconnecter **ne redémarre pas** la carte.
- Déconnecter ou fermer la fenêtre coupe toutes les notes ; COUPER LES NOTES les coupe tout de suite.
  Ce n'est pas un arrêt d'urgence.
- Reconnexion automatique (câble, port MIDI), et au lancement suivant.
- Liaison série à 115200 bauds. Réglages du pont : `%APPDATA%\PontMIDI\config.json`.

## Mettre à jour le boîtier

Bouton **METTRE À JOUR LE BOÎTIER**, port série choisi, **bobines débranchées** :

- « Oui » installe la version fournie avec l'exe ; « Non » permet de choisir un fichier `.bin`.
- Le pont se déconnecte, puis : lecture de l'adresse MAC, comparaison de la table de partitions de la carte
  avec celle attendue (différente : refus, rien n'est écrit), **sauvegarde des réglages** dans
  `%APPDATA%\PontMIDI\sauvegardes`, écriture du programme seul à `0x10000`, puis relecture.
- La mémoire MIDI et les réglages ne sont pas touchés. Le boîtier redémarre, tout désarmé ; le pont se reconnecte.

**Carte neuve** (table différente) : Thunder Link propose l'**installation complète**. Toute la carte est
d'abord sauvegardée (4 Mo), puis chargeur, table, sélecteur de démarrage, programme et mémoire MIDI sont
écrits et relus ; les réglages repartent du profil « Prudent ».

Depuis les sources (sans exe), la mise à jour a besoin de `pont/embed/partitions_avec_midi.bin` (copie de
`firmware/partitions_avec_midi.bin`, faite par `build.py`) ; sans programme fourni, Thunder Link demande
directement le fichier `.bin` à écrire. L'installation complète a besoin des autres fichiers dans `pont/embed/`.

Fermer Thunder Link avant de flasher par un autre moyen (arduino-cli, esptool) : un seul programme à la fois
sur le port série.

## Essais sans carte

```
python pont/test_pont.py
python pont/test_flasher.py
```
