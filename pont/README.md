# MIDI bridge and interrupter update

**Thunder Link** Windows program: creates the "Thunder Link" MIDI output and sends it to the board over USB
(replaces Hairless MIDI and loopMIDI), and updates the interrupter's firmware.

Full documentation: [`docs/PC_SOFTWARE.md`](../docs/PC_SOFTWARE.md).

| File | Role |
|---|---|
| `pont_midi.py` | Window (tkinter): MIDI bridge, UPDATE THE INTERRUPTER button |
| `pont_core.py` | MIDI inputs (python-rtmidi), virtual output (teVirtualMIDI), serial port |
| `flasher.py` | Update and full installation with esptool (backup, writing, verification) |
| `driver.py` | Detection of the teVirtualMIDI driver, loopMIDI installation (hash and signature checked) |
| `build.py` | Builds `dist/ThunderLink.exe` (PyInstaller) |
| `test_pont.py`, `test_flasher.py` | Tests without a board |

```
pip install python-rtmidi pyserial esptool        # run from the sources: python pont_midi.py
pip install pyinstaller                           # exe to publish: python build.py --public
```

`python build.py --public`: exe to distribute, without the loopMIDI installer (the user installs it
themselves), MIDI memory with the public domain titles (`firmware/midi_public.bin`, otherwise empty), refused if the interrupter firmware has the emergency stop disabled.
`python build.py` alone embeds the loopMIDI installer and `firmware/midi_memoire.bin`:
**personal use, do not redistribute**.
