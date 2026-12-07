# Notices et crédits

Thunder Link est distribué sous la **Mozilla Public License 2.0** (fichier [`LICENSE`](../../LICENSE)).

## Syntherrupter

Thunder Link est parti de **Syntherrupter**, de Max Zuidberg (MMMZZZZ),
<https://github.com/MMMZZZZ/Syntherrupter>, sous licence **MPL-2.0**.

- Une première version (v1) était un portage de Syntherrupter sur ESP32. La version actuelle (v2) est
  une réécriture complète ; Syntherrupter a servi de référence pour l'organisation de l'interface.
- Certains fichiers de `src/hal/` viennent de ce portage et gardent leur en-tête d'origine
  (par exemple `src/hal/Buffer.h`, auteur Max Zuidberg).
- `src/ui/Fonts.h` contient l'ordre des polices et la largeur des caractères lus dans le fichier
  d'écran Nextion de Syntherrupter **v4.3.0-beta.4**. L'interface s'affiche avec ce fichier d'écran,
  qui n'est pas inclus ici : voir [`docs/fr/INSTALLATION.md`](INSTALLATION.md).

## Mode QCW : générateur de rampe de Finn Hammer

La forme du tir QCW et ses valeurs (WICK de 2 ms, ontime décalé de 1 ms, rampe puis descente au cinquième de la
montée, PWM du buck vers 31 kHz) reprennent le générateur de rampe QCW de **Finn Hammer**
(`QCW_ramp_generator.ino`, 2019). Le code de Thunder Link est écrit pour l'ESP32 (`src/engine/Qcw.cpp`) ;
le croquis de Finn Hammer n'est pas inclus dans ce dépôt.

## Logiciel PC (`pont/`)

Le code du pont est fourni ; les éléments suivants ne sont pas dans le dépôt et gardent leur propre licence :

- **teVirtualMIDI / loopMIDI**, de Tobias Erichsen (<https://www.tobias-erichsen.de/software/loopmidi.html>) :
  pilote du port MIDI virtuel, gratuit pour un usage non commercial, **à installer par l'utilisateur**.
  Sans `--public`, `pont/build.py` télécharge son installateur officiel et l'embarque dans l'exe : un tel exe
  est pour un usage personnel, **ne pas le redistribuer** sans l'accord de l'auteur de loopMIDI.
- **esptool** (Espressif, GPL-2.0-or-later), **python-rtmidi** (MIT), **pyserial** (BSD-3-Clause),
  **PyInstaller** : installés par `pip` ; embarqués dans l'exe construit (voir plus bas).
- Pilote USB **CP210x** de Silicon Labs : à télécharger chez Silicon Labs, non inclus.

## Contenu de `ThunderLink.exe` publié (Releases)

Construit par `python pont/build.py --public` (PyInstaller). Il contient :

- le code du pont (ce dépôt, MPL-2.0) et le programme du boîtier compilé depuis ce dépôt ;
- **esptool** (Espressif, GPL-2.0-or-later) : <https://github.com/espressif/esptool> ;
- **python-rtmidi** et RtMidi (MIT) : <https://github.com/SpotlightKid/python-rtmidi> ;
- **pyserial** (BSD-3-Clause) : <https://github.com/pyserial/pyserial> ;
- l'interpréteur **Python** (licence PSF) et Tcl/Tk (licence de type BSD) ;
- le chargeur de démarrage de l'ESP32 (core Arduino ESP32 d'Espressif, Apache-2.0).

Il ne contient **pas l'installateur de loopMIDI** (à télécharger chez son auteur).

## Fichiers MIDI

Le dépôt ne contient aucun fichier MIDI. `ThunderLink.exe` publié installe 12 fichiers MIDI de compositions
du domaine public : Bach, Beethoven, Pachelbel, Grieg, Joplin, Strauss et airs traditionnels (liste dans
[`tools/midi_public.txt`](../../tools/midi_public.txt)). Les compositions sont libres ; l'auteur de chaque
transcription `.mid` n'est pas connu : si vous en êtes l'auteur et souhaitez une mention ou son retrait,
ouvrez une issue.

`tools/midi_memoire.py` fabrique la mémoire MIDI du boîtier à partir de vos propres fichiers ; vérifiez que
vous avez le droit de les utiliser.
