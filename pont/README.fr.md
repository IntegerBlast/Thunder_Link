# Pont MIDI et mise à jour du boîtier

Logiciel Windows **Thunder Link** : crée la sortie MIDI « Thunder Link » et l'envoie à la carte par USB
(remplace Hairless MIDI et loopMIDI), et met à jour le programme du boîtier.

Documentation complète : [`docs/fr/LOGICIEL_PC.md`](../docs/fr/LOGICIEL_PC.md).

| Fichier | Rôle |
|---|---|
| `pont_midi.py` | Fenêtre (tkinter) : pont MIDI, bouton METTRE À JOUR LE BOÎTIER |
| `pont_core.py` | Entrées MIDI (python-rtmidi), sortie virtuelle (teVirtualMIDI), port série |
| `flasher.py` | Mise à jour et installation complète par esptool (sauvegarde, écriture, relecture) |
| `driver.py` | Détection du pilote teVirtualMIDI, installation de loopMIDI (empreinte et signature vérifiées) |
| `build.py` | Construit `dist/ThunderLink.exe` (PyInstaller) |
| `test_pont.py`, `test_flasher.py` | Essais sans carte |

```
pip install python-rtmidi pyserial esptool        # lancer depuis les sources : python pont_midi.py
pip install pyinstaller                           # exe à publier : python build.py --public
```

`python build.py --public` : exe à distribuer, sans l'installateur de loopMIDI (l'utilisateur l'installe
lui-même), mémoire MIDI des titres du domaine public (`firmware/midi_public.bin`, sinon vide), refusé si le programme du boîtier a l'arrêt d'urgence désactivé.
`python build.py` seul embarque l'installateur de loopMIDI et `firmware/midi_memoire.bin` :
**usage personnel, ne pas redistribuer**.
