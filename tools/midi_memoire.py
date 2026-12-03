"""Fabrique l'image de la memoire MIDI (partition "midi" : 0x1A0000, 2,375 Mo) a partir de fichiers .mid.

    python tools/midi_memoire.py "C:/chemin/vers/mes fichiers midi"      (dossiers parcourus, sous-dossiers compris)
    python tools/midi_memoire.py DOSSIER --sans AC_DC_-_Thunderstruck.mid   (fichiers ecartes, par nom)
    python tools/midi_memoire.py DOSSIER --garder LISTE.txt   (liste midi_memoire.txt retouchee a la main :
        seuls les titres encore presents sont gardes ; les fichiers retires sont ajoutes a midi_ecartes.txt)
Les fichiers ecartes par defaut sont dans tools/midi_ecartes.txt (un nom par ligne).
    -> firmware/midi_memoire.bin et firmware/midi_memoire.txt (liste)

Puis, carte branchee, PontMIDI ferme :
    esptool --chip esp32 --port COM4 --baud 230400 write-flash 0x1A0000 firmware/midi_memoire.bin
Le programme et les reglages ne sont pas touches. Format : voir src/player/MidiPack.h.
"""
import os
import re
import struct
import sys
import unicodedata

PART_OFFSET, PART_SIZE = 0x1A0000, 0x260000
ENTRY, NAME, MAX = 64, 52, 200
here = os.path.dirname(os.path.abspath(__file__))
out_dir = os.path.join(here, "..", "firmware")


def screen_name(path):
    """Nom affiche : sans extension, caracteres que l'ecran sait dessiner, 48 octets UTF-8 au plus."""
    n = os.path.splitext(os.path.basename(path))[0]
    n = "".join(c if (c.isprintable() and ord(c) < 256) else unicodedata.normalize("NFKD", c).encode("latin-1", "ignore").decode("latin-1") for c in n)
    n = " ".join(n.replace('"', "'").replace("\\", "-").split()) or "sans nom"
    while len(n.encode("utf-8")) > 48:
        n = n[:-1]
    return n


def check(data):
    """En-tete MIDI lisible, format 0 ou 1, au moins une piste."""
    if len(data) < 22 or data[:4] != b"MThd":
        return "pas un fichier MIDI"
    hlen, fmt, ntrk, div = struct.unpack(">IHHH", data[4:14])
    if hlen < 6 or fmt > 1 or ntrk == 0 or div == 0:
        return "format %d non lu" % fmt
    if b"MTrk" not in data[8 + hlen:8 + hlen + 64]:
        return "aucune piste"
    return ""


def kept_names(path):
    """Noms des titres d'une liste midi_memoire.txt (lignes « 12  Nom  (345 o) »)."""
    names = set()
    for line in open(path, encoding="utf-8"):
        m = re.match(r"^\s*\d+\s+(.*?)\s+\(\d+ o\)\s*$", line)
        if m:
            names.add(m.group(1))
    return names


def main(dirs, skip, keep=None):
    skip = {n.lower() for n in skip}
    files = []
    rel = {}
    for d in dirs:
        if os.path.isfile(d):
            files.append(d)
            continue
        for root, _, names in os.walk(d):
            for n in names:
                rel[os.path.join(root, n)] = os.path.relpath(os.path.join(root, n), d).replace("\\", "/")
        for root, _, names in os.walk(d):
            files += [os.path.join(root, n) for n in names if n.lower().endswith((".mid", ".midi"))]
    entries, seen, report = [], {}, []
    for f in sorted(files, key=lambda p: screen_name(p).lower()):
        if os.path.basename(f).lower() in skip or rel.get(f, "").lower() in skip:
            report.append("ECARTE  %s : demande" % f)
            continue
        data = open(f, "rb").read()
        why = check(data)
        if not why and data in seen.values():
            why = "doublon de « %s »" % next(k for k, v in seen.items() if v == data)
        if why:
            report.append("ECARTE  %s : %s" % (f, why))
            continue
        name = screen_name(f)
        base, k = name, 2
        while name in seen:
            name = "%s (%d)" % (base[:44], k)
            k += 1
        seen[name] = data
        entries.append((name, data, f))
    if keep is not None:
        # Noms calcules sur l'ensemble (memes numeros « (2) » que la liste d'origine).
        gone = [e for e in entries if e[0] not in keep]
        missing = keep - {e[0] for e in entries}
        entries = [e for e in entries if e[0] in keep]
        kept_files = {os.path.basename(e[2]).lower() for e in entries}
        new_skip = []
        for name, _, f in gone:
            report.append("ECARTE  %s : retire de la liste" % f)
            b = os.path.basename(f)
            # Meme nom de fichier qu'un titre garde (autre sous-dossier) : on note le chemin.
            new_skip.append(rel.get(f, b) if b.lower() in kept_files else b)
        for n in sorted(missing):
            report.append("INTROUVABLE dans le dossier : %s" % n)
        if new_skip:
            with open(os.path.join(here, "midi_ecartes.txt"), "a", encoding="utf-8") as t:
                t.write("# Retires de la liste (midi_memoire.txt retouchee)\n")
                t.writelines(b + "\n" for b in new_skip)
    entries = [(n, d) for n, d, _ in entries]
    if len(entries) > MAX:
        report.append("ECARTES : %d fichiers au-dela de %d" % (len(entries) - MAX, MAX))
        entries = entries[:MAX]
    head = 8 + len(entries) * ENTRY
    total = head + sum(len(d) for _, d in entries)
    while total > PART_SIZE:
        name, data = entries.pop()
        report.append("ECARTE  %s : plus de place" % name)
        head -= ENTRY
        total = head + sum(len(d) for _, d in entries)
    index, body, pos = b"", b"", head
    for name, data in entries:
        index += name.encode("utf-8").ljust(NAME, b"\0") + struct.pack("<III", pos, len(data), 0)
        body += data
        pos += len(data)
    image = b"IMID" + struct.pack("<HH", 1, len(entries)) + index + body
    os.makedirs(out_dir, exist_ok=True)
    open(os.path.join(out_dir, "midi_memoire.bin"), "wb").write(image)
    with open(os.path.join(out_dir, "midi_memoire.txt"), "w", encoding="utf-8") as t:
        t.write("%d fichiers, %d Ko sur %d Ko\n\n" % (len(entries), len(image) // 1024, PART_SIZE // 1024))
        t.writelines("%3d  %s  (%d o)\n" % (i + 1, n, len(d)) for i, (n, d) in enumerate(entries))
        t.write("\n" + "\n".join(report) + "\n")
    print("%d fichiers, %d Ko sur %d Ko ; %d ecartes" % (len(entries), len(image) // 1024, PART_SIZE // 1024, len(report)))
    for r in report:
        print(" ", r)


if __name__ == "__main__":
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    args, skip, keep = sys.argv[1:], [], None
    if "--garder" in args:
        i = args.index("--garder")
        keep = kept_names(args[i + 1])
        del args[i:i + 2]
    while "--sans" in args:
        i = args.index("--sans")
        skip.append(args[i + 1])
        del args[i:i + 2]
    lst = os.path.join(here, "midi_ecartes.txt")
    if os.path.exists(lst):
        skip += [l.strip() for l in open(lst, encoding="utf-8") if l.strip() and not l.startswith("#")]
    main(args, skip, keep)
