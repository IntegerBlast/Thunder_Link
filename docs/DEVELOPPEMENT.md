# Développement

## Architecture

Croquis Arduino (core esp32 **3.3.0** ; la 4.0.0 ne compile pas `src/hal/RMTOut.cpp`), ESP32 bicœur :

- **Cœur 1, réservé au signal** : boucle du moteur et interruptions de sortie. Il n'attend jamais l'écran,
  le Wi-Fi ni la flash.
- **Cœur 0** : interface Nextion, surveillance (arrêt d'urgence, écran, moteur), lecteur, Wi-Fi, enregistrements.
- Commandes interface → moteur par dépôt de réglages ; état moteur → interface par copie. Aucune donnée
  modifiée des deux côtés.
- **Arrêt** : `Safety::trip(cause)`, appelable de partout (y compris sous interruption), coupe les broches et
  désarme tout.

| Dossier | Contenu |
|---|---|
| `src/engine/` | `Engine` (réglages et MIDI → impulsions datées), `Synth` (voix, enveloppes, percussions), `Limiter` (limites et duty en fenêtre glissante de 100 ms), `Output` (file d'impulsions, contrôle final), `MidiParser` |
| `src/safety/` | Armement, causes d'arrêt, acquittement, sorties physiques et bobines en service |
| `src/hal/` | `RMTOut` (impulsions par le RMT, accès direct aux registres), `MidiIn` (MIDI DIN décodé par capture MCPWM des fronts), `MIDIDecoder`, `Buffer` |
| `src/ui/` | `Screen` (liaison Nextion : paquets de dessin acquittés, 115200 puis 921600 bauds), `UI` (pages), `Docs` (schémas et manuel affichés), `Fonts` (largeurs des polices de l'écran) |
| `src/player/` | `Smf` (fichiers MIDI formats 0 et 1), `PlayerCore` (lecture dans le temps : producteur cœur 0, consommateur cœur 1), `Player`, `MidiPack` (format de la mémoire MIDI) |
| `src/net/` | `Net` (point d'accès ou box, portail captif, mDNS `interrupteur.local`), `WebPage` (page unique), `WebBridge` (aucune commande pour armer, acquitter ou lancer), `WebAuth` (code → jeton) |
| `src/config/` | `Settings` (profils, bobines, canaux, enveloppes, playlist…), `Store` (enregistrement en flash : chaque écriture va dans l'emplacement suivant, une coupure pendant l'écriture ne perd rien) |

L'interface est **dessinée par l'ESP32** (commandes `fill`, `line`, `xstr`… envoyées à l'écran) : le fichier
d'écran ne sert qu'à fournir les polices. Chaque paquet de dessin est suivi d'une lecture dont la réponse
prouve que l'écran est vivant (c'est aussi le chien de garde « ÉCRAN PERDU »).

## Simulation sur PC

Le cœur du programme n'a pas de dépendance matérielle : il est compilé et essayé sur PC, avec de faux écran,
flash, réseau et lecteur (`test/stubs/`).

```
pip install ziglang          # si ni g++ ni clang++ ne sont installés
python test/run_tests.py     # tous les essais
python test/run_tests.py ui  # seulement ceux dont le nom contient « ui »
```

| Essai | Ce qu'il vérifie |
|---|---|
| `test_core` | Sorties, limites, causes d'arrêt ; charge aléatoire avec interruptions retardées |
| `test_midi` | Du MIDI jusqu'aux broches : voix, enveloppes, percussions |
| `test_player` | Fichiers MIDI (y compris abîmés au hasard), temps, file vers le moteur |
| `test_settings` | Profils et enregistrement : coupure de courant à chaque moment d'une écriture, flash corrompue, conversion des anciens formats, aucune écriture bobine armée |
| `test_web` | Commandes web valides, refusées, octets au hasard, accès par code, JSON |
| `test_ui` | Toutes les pages de l'interface et le moteur Transient, sur un faux écran |
| `test_boot` | Démarrage de l'écran et passage à 921600 bauds |

Variables utiles :

- `UI_DUMP=ui.txt` : enregistre ce que l'interface envoie à l'écran ; `python test/apercu.py ui.txt apercu.png dossier`
  en fait une image de toutes les pages, et une image par page dans `dossier`.
- `MIDI_IMAGE=firmware/midi_memoire.bin` : relit une vraie mémoire MIDI.
- `REAL_SETTINGS=<sauvegarde>` : charge une sauvegarde de réglages lue sur une carte.

## Numéro de version

`FW_BASE` (dans `src/Config.h`, par exemple `1.8`) suivi du nombre de commits git : `1.8.170`.
`python tools/version.py` écrit `src/Version.h` avant chaque compilation ; un `+` signale des changements
non commités. Si `tools/build.txt` existe, son numéro remplace le nombre de commits.

L'écran, la page web, le logiciel PC et les guides PDF lisent ce numéro.

## Guides PDF

Générés par des scripts Python (`pip install reportlab pillow`, polices Arial de Windows). Les broches et
l'état de l'arrêt d'urgence sont lus dans `src/Config.h`.

```
cd docs
python make_wiring.py           # Plans_de_cablage.pdf
python ../tools/image_cablage.py  # images/cablage.png du README (pip install pymupdf)
python make_estop_guide.py      # Guide_arret_urgence.pdf
python make_sd_guide.py         # Guide_module_SD.pdf
set UI_DUMP=ui.txt && python ../test/run_tests.py ui
python ../test/apercu.py ui.txt apercu.png pages
python make_guide.py pages      # Guide_interface.pdf
```

## Banc de l'écran

`proto/nextion_bench.py PORT [921600] [--touch secondes]` mesure depuis le PC le temps de dessin et la latence
tactile de l'écran Nextion (branché par un adaptateur USB-série).

## Contribuer

- Garder le cœur 1 libre de toute attente (écran, flash, réseau).
- Toute nouvelle source d'impulsions passe par `Output` et le `Limiter` : pas d'accès direct aux broches.
- Ne jamais ajouter de commande web qui arme, acquitte ou lance.
- Lancer `python test/run_tests.py` avant chaque proposition ; les essais sur carte se font bobines débranchées.
