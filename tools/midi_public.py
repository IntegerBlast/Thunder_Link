"""Memoire MIDI de l'exe public : seulement les titres de tools/midi_public.txt (compositions du domaine public),
pris dans firmware/midi_memoire.bin.

    python tools/midi_public.py      -> firmware/midi_public.bin (meme format, src/player/MidiPack.h)

pont/build.py --public l'embarque s'il existe (sinon memoire vide). tools/publier.py le copie dans la copie
publique (dossier firmware/, ignore par git : les fichiers MIDI ne vont pas dans le depot, seulement dans l'exe).
"""
import os
import struct
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
FW = os.path.join(HERE, "..", "firmware")
ENTRY, NAME = 64, 52


def read(path):
    data = open(path, "rb").read()
    assert data[:4] == b"IMID" and struct.unpack("<H", data[4:6])[0] == 1, "pas une memoire MIDI"
    n = struct.unpack("<H", data[6:8])[0]
    out = {}
    for i in range(n):
        e = data[8 + i * ENTRY:8 + (i + 1) * ENTRY]
        name = e[:NAME].split(b"\0")[0].decode("utf-8")
        start, length, _ = struct.unpack("<III", e[NAME:])
        out[name] = data[start:start + length]
    return out


def pack(entries):
    head = 8 + len(entries) * ENTRY
    index, body, pos = b"", b"", head
    for name, data in entries:
        index += name.encode("utf-8").ljust(NAME, b"\0") + struct.pack("<III", pos, len(data), 0)
        body += data
        pos += len(data)
    return b"IMID" + struct.pack("<HH", 1, len(entries)) + index + body


if __name__ == "__main__":
    names = [l.strip() for l in open(os.path.join(HERE, "midi_public.txt"), encoding="utf-8")
             if l.strip() and not l.startswith("#")]
    have = read(os.path.join(FW, "midi_memoire.bin"))
    missing = [n for n in names if n not in have]
    if missing:
        sys.exit("ECHEC : absents de firmware/midi_memoire.bin : %s" % ", ".join(missing))
    image = pack([(n, have[n]) for n in sorted(names, key=str.lower)])
    open(os.path.join(FW, "midi_public.bin"), "wb").write(image)
    print("firmware/midi_public.bin : %d titres, %d Ko" % (len(names), len(image) // 1024))
