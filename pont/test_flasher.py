"""Mise a jour du boitier (flasher.py) sur une fausse carte : ordre des etapes, refus, sauvegarde.
    python test_flasher.py"""
import os
import re
import shutil
import sys
import tempfile

import flasher

fails = 0


def check(ok, what):
    global fails
    if not ok:
        fails += 1
        print("  ECHEC :", what)


class FakeBoard:
    """Flash de 4 Mo ; journal des commandes esptool."""
    def __init__(self, table, mac="24:0a:c4:00:00:01"):
        self.mem = bytearray(b"\xff" * 0x400000)
        self.mem[flasher.PT_ADDR:flasher.PT_ADDR + len(table)] = table
        self.mem[flasher.SET_ADDR:flasher.SET_ADDR + 8] = b"REGLAGES"
        self.mac, self.cmds, self.corrupt, self.size_mb = mac, [], False, 4

    def run(self, args):
        self.cmds.append(args[0])
        if args[0] == "read-mac":
            return "Chip type: ESP32\nMAC: %s\n" % self.mac if self.mac else "A fatal error occurred"
        if args[0] == "flash-id":
            return "MAC: %s\nDetected flash size: %dMB\n" % (self.mac, self.size_mb) if self.mac else "A fatal error occurred"
        if args[0] == "erase-region":
            a, n = int(args[1], 16), int(args[2], 16)
            self.mem[a:a + n] = b"\xff" * n
            return "Erase completed"
        if args[0] in ("write-flash", "verify-flash") and len([x for x in args[1:] if x.startswith("0x")]) > 1:
            pairs = [x for x in args[1:] if not x.startswith("--") and x not in ("keep",)]
            out = []
            for i in range(0, len(pairs), 2):
                a, data = int(pairs[i], 16), open(pairs[i + 1], "rb").read()
                if args[0] == "write-flash":
                    self.mem[a:a + len(data)] = data
                    out.append("Wrote %d bytes" % len(data))
                else:
                    if bytes(self.mem[a:a + len(data)]) != data:
                        raise flasher.UpdateError("Verification failed (digest mismatch)")
                    out.append("Verification successful (digest matched).")
            return "\n".join(out)
        a = int(args[1], 16)
        if args[0] == "read-flash":
            n = int(args[2], 16)
            with open(args[3], "wb") as f:
                f.write(bytes(self.mem[a:a + n]))
            return "Read %d bytes" % n
        data = open(args[2], "rb").read()
        if args[0] == "write-flash":
            if self.corrupt:
                data = data[:-1] + b"\x00"
            self.mem[a:a + len(data)] = data
            return "Wrote %d bytes\nHash of data verified." % len(data)
        if args[0] == "verify-flash":
            if bytes(self.mem[a:a + len(data)]) != data:
                raise flasher.UpdateError("Verification failed (digest mismatch)")
            return "Verification successful (digest matched)."
        raise AssertionError(args)


tmp = tempfile.mkdtemp()
try:
    table = bytes(range(256)) * 12  # 0xC00
    tpath = os.path.join(tmp, "table.bin")
    open(tpath, "wb").write(table)
    app = os.path.join(tmp, "app.bin")
    img = b"\xe9" + b"\x00" * 3000 + b"Thunder Link 1.6.100 par @CreatyBin" + b"\x11" * 5000
    open(app, "wb").write(img)
    backups = os.path.join(tmp, "sauvegardes")

    print("Mise a jour normale : MAC, table, sauvegarde, ecriture, verification")
    b = FakeBoard(table)
    logs = []
    r = flasher.update("COM9", app, tpath, backups, log=logs.append, run=b.run)
    check(b.cmds == ["read-mac", "read-flash", "read-flash", "write-flash", "verify-flash"], "ordre %s" % b.cmds)
    check(r["mac"] == "24:0a:c4:00:00:01" and r["version"] == "1.6.100", "resultat %s" % r)
    check(bytes(b.mem[flasher.APP_ADDR:flasher.APP_ADDR + len(img)]) == img, "programme a 0x10000")
    check(open(r["backup"], "rb").read()[:8] == b"REGLAGES" and os.path.getsize(r["backup"]) == flasher.SET_LEN, "sauvegarde")
    check(b.mem[flasher.SET_ADDR:flasher.SET_ADDR + 8] == b"REGLAGES", "reglages intacts")
    check(any("24:0a:c4" in t for t in logs) and any("1.6.100" in t for t in logs), "journal %s" % logs)

    print("Table de partitions differente : rien d'ecrit, pas de sauvegarde")
    b = FakeBoard(table[:-1] + b"\x00")
    before = bytes(b.mem)
    try:
        flasher.update("COM9", app, tpath, os.path.join(tmp, "s2"), log=lambda t: None, run=b.run)
        check(False, "accepte")
    except flasher.UpdateError as e:
        check("table" in str(e), str(e))
    check(bytes(b.mem) == before and "write-flash" not in b.cmds and not os.path.exists(os.path.join(tmp, "s2")), "rien d'ecrit")

    print("Fichier qui n'est pas un programme ; trop grand ; carte absente")
    bad = os.path.join(tmp, "bad.bin")
    open(bad, "wb").write(b"PK\x03\x04" + b"\x00" * 5000)
    b = FakeBoard(table)
    for path, what in ((bad, "ESP32"), ):
        try:
            flasher.update("COM9", path, tpath, backups, log=lambda t: None, run=b.run)
            check(False, "fichier accepte")
        except flasher.UpdateError as e:
            check(what in str(e), str(e))
    check(not b.cmds, "carte touchee pour un mauvais fichier")
    big = os.path.join(tmp, "big.bin")
    open(big, "wb").write(b"\xe9" + b"\x00" * flasher.APP_MAX)
    try:
        flasher.update("COM9", big, tpath, backups, log=lambda t: None, run=b.run)
        check(False, "trop grand accepte")
    except flasher.UpdateError as e:
        check("trop grand" in str(e), str(e))
    b = FakeBoard(table, mac=None)
    try:
        flasher.update("COM9", app, tpath, backups, log=lambda t: None, run=b.run)
        check(False, "sans carte")
    except flasher.UpdateError as e:
        check("introuvable" in str(e) and "write-flash" not in b.cmds, str(e))

    print("Ecriture qui ne se relit pas : erreur")
    b = FakeBoard(table)
    b.corrupt = True
    try:
        flasher.update("COM9", app, tpath, backups, log=lambda t: None, run=b.run)
        check(False, "verification ignoree")
    except flasher.UpdateError as e:
        check("Verification" in str(e), str(e))

    print("Carte neuve : la mise a jour refuse (TableMismatch), l'installation complete ecrit tout")
    blank = FakeBoard(b"\xff" * len(table))
    blank.mem[flasher.SET_ADDR:flasher.SET_ADDR + 8] = b"\xff" * 8
    try:
        flasher.update("COM9", app, tpath, os.path.join(tmp, "s3"), log=lambda t: None, run=blank.run)
        check(False, "carte neuve acceptee")
    except flasher.TableMismatch as e:
        check("installation complète" in str(e), str(e))
    files = {}
    for k, n in (("bootloader", 25000), ("boot_app0", 8192), ("midi", 300000)):
        files[k] = os.path.join(tmp, k + ".bin")
        open(files[k], "wb").write(bytes([len(k)]) * n)
    files["table"], files["app"] = tpath, app
    blank.mem[flasher.SET_ADDR:flasher.SET_ADDR + 4] = b"OLD!"
    logs = []
    r = flasher.install("COM9", files, os.path.join(tmp, "s4"), log=logs.append, run=blank.run)
    check(blank.cmds[-4:] == ["read-flash", "erase-region", "write-flash", "verify-flash"] and blank.cmds[-5] == "flash-id", "ordre %s" % blank.cmds)
    check(os.path.getsize(r["backup"]) == flasher.FLASH_MIN and open(r["backup"], "rb").read()[flasher.SET_ADDR:flasher.SET_ADDR + 4] == b"OLD!", "sauvegarde complete avant tout")
    for k, a in (("bootloader", flasher.BOOT_ADDR), ("table", flasher.PT_ADDR), ("boot_app0", flasher.OTA_ADDR), ("app", flasher.APP_ADDR), ("midi", flasher.MIDI_ADDR)):
        d = open(files[k], "rb").read()
        check(bytes(blank.mem[a:a + len(d)]) == d, "%s a %x" % (k, a))
    check(bytes(blank.mem[flasher.SET_ADDR:flasher.SET_ADDR + flasher.SET_LEN]) == b"\xff" * flasher.SET_LEN, "reglages effaces")
    check(r["version"] == "1.6.100", r)
    # puis la mise a jour normale accepte cette carte
    r2 = flasher.update("COM9", app, tpath, os.path.join(tmp, "s5"), log=lambda t: None, run=blank.run)
    check(r2["mac"] == blank.mac, "mise a jour apres installation")
    small = FakeBoard(b"\xff" * len(table)); small.size_mb = 2
    try:
        flasher.install("COM9", files, os.path.join(tmp, "s6"), log=lambda t: None, run=small.run)
        check(False, "flash 2 Mo acceptee")
    except flasher.UpdateError as e:
        check("4 Mo" in str(e) and "write-flash" not in small.cmds and "read-flash" not in small.cmds, str(e))
    bigmidi = os.path.join(tmp, "bigmidi.bin"); open(bigmidi, "wb").write(b"\0" * (flasher.MIDI_MAX + 1))
    try:
        flasher.install("COM9", dict(files, midi=bigmidi), os.path.join(tmp, "s7"), log=lambda t: None, run=FakeBoard(table).run)
        check(False, "memoire MIDI trop grande acceptee")
    except flasher.UpdateError as e:
        check("incohérents" in str(e), str(e))

    print("Version lue dans l'image")
    check(flasher.image_version(b"xx Thunder Link 1.6.83+ par @CreatyBin") == "1.6.83+" and flasher.image_version(b"rien") == "?", "version")
finally:
    shutil.rmtree(tmp, ignore_errors=True)

print("\n%d ECHEC(S)" % fails if fails else "\nTOUT EST BON")
sys.exit(1 if fails else 0)
