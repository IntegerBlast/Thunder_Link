"""Mise a jour du boitier depuis Thunder Link, par le cable USB.

Meme procedure que pour un flash fait a la main, dans cet ordre, et rien d'autre :
  1. adresse MAC de la carte (identification, journal) ;
  2. table de partitions lue et comparee a celle attendue (avec la partition "midi") :
     differente -> refus, rien n'est ecrit ;
  3. reglages (0x190000, 64 Ko) sauvegardes sur le PC ;
  4. programme seul ecrit a 0x10000 (la memoire MIDI et les reglages ne sont pas touches),
     puis relu et compare ; la carte redemarre (tout desarme, ontime a 0).
Le fichier doit etre une image ESP32 ("\\xe9" en tete) de moins de 1,5 Mo.

Carte neuve (ou autre installation) : la table differe, update() refuse avec
TableMismatch. install() fait alors l'installation complete : sauvegarde de toute
la memoire de la carte sur le PC, puis chargeur (0x1000), table (0x8000), selecteur
de demarrage (0xe000), programme (0x10000), memoire MIDI (0x1A0000), reglages effaces
(valeurs prudentes au premier demarrage), tout relu.
"""
import contextlib
import io
import os
import re
import tempfile
import time

APP_ADDR = 0x10000
APP_MAX = 0x180000          # partition app0 (1,5 Mo)
PT_ADDR, PT_LEN = 0x8000, 0xC00
SET_ADDR, SET_LEN = 0x190000, 0x10000
BAUD = "460800"


FLASH_MIN = 4 * 1024 * 1024
BOOT_ADDR, OTA_ADDR, MIDI_ADDR = 0x1000, 0xE000, 0x1A0000
MIDI_MAX = 0x260000


class UpdateError(Exception):
    pass


class TableMismatch(UpdateError):
    """Table de partitions differente (carte neuve) : installation complete necessaire."""


def image_version(data):
    """Version lue dans l'image ("Thunder Link 1.6.100 par"), ou "?"."""
    m = re.search(rb"Thunder Link ([0-9][0-9.+]*) par", data)
    return m.group(1).decode() if m else "?"


def check_image(path):
    with open(path, "rb") as f:
        data = f.read()
    if len(data) < 1024 or data[0] != 0xE9:
        raise UpdateError("ce fichier n'est pas un programme ESP32")
    if len(data) > APP_MAX:
        raise UpdateError("programme trop grand (%d octets, %d au plus)" % (len(data), APP_MAX))
    return data


def _esptool_main():
    import esptool
    return esptool.main


def update(port, app_path, table_path, backup_dir, log=print, run=None):
    """Met a jour la carte sur port. run(args) -> texte (esptool) ; erreurs : UpdateError."""
    if run is None:
        main = _esptool_main()

        def run(args):
            out = io.StringIO()
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
                try:
                    main(["--port", port, "--baud", BAUD] + args)
                except SystemExit as e:
                    if e.code not in (0, None):
                        raise UpdateError(out.getvalue().strip().splitlines()[-1] if out.getvalue().strip() else "esptool : échec")
                except Exception as e:  # FatalError, port occupe...
                    raise UpdateError(str(e) or e.__class__.__name__)
            return out.getvalue()

    data = check_image(app_path)
    version = image_version(data)
    with open(table_path, "rb") as f:
        table = f.read()
    log("programme : %s (%d octets)" % (version, len(data)))

    out = run(["read-mac"])
    m = re.search(r"MAC:\s*([0-9a-fA-F:]{17})", out)
    if not m:
        raise UpdateError("carte introuvable sur %s (port, câble ?)" % port)
    mac = m.group(1).lower()
    log("carte %s" % mac)

    with tempfile.TemporaryDirectory() as tmp:
        pt = os.path.join(tmp, "table.bin")
        run(["read-flash", hex(PT_ADDR), hex(PT_LEN), pt])
        with open(pt, "rb") as f:
            got = f.read()
        if got[:len(table)] != table:
            raise TableMismatch("table de partitions différente (carte neuve ?) : installation complète nécessaire, rien n'a été écrit")
        log("table de partitions : conforme")

    os.makedirs(backup_dir, exist_ok=True)
    backup = os.path.join(backup_dir, "reglages_%s_%s.bin" % (mac.replace(":", ""), time.strftime("%Y%m%d_%H%M%S")))
    run(["read-flash", hex(SET_ADDR), hex(SET_LEN), backup])
    if not os.path.exists(backup) or os.path.getsize(backup) != SET_LEN:
        raise UpdateError("sauvegarde des réglages impossible, rien n'a été écrit")
    log("réglages sauvegardés : %s" % backup)

    log("écriture du programme (environ 20 s)...")
    run(["write-flash", hex(APP_ADDR), app_path])
    out = run(["verify-flash", hex(APP_ADDR), app_path])
    if "successful" not in out.lower():
        raise UpdateError("vérification incertaine : refaire la mise à jour")
    log("programme écrit et vérifié ; la carte redémarre (tout désarmé)")
    return {"mac": mac, "version": version, "backup": backup}


def _default_run(port):
    main = _esptool_main()

    def run(args):
        out = io.StringIO()
        with contextlib.redirect_stdout(out), contextlib.redirect_stderr(out):
            try:
                main(["--port", port, "--baud", BAUD] + args)
            except SystemExit as e:
                if e.code not in (0, None):
                    raise UpdateError(out.getvalue().strip().splitlines()[-1] if out.getvalue().strip() else "esptool : échec")
            except Exception as e:
                raise UpdateError(str(e) or e.__class__.__name__)
        return out.getvalue()
    return run


def install(port, files, backup_dir, log=print, run=None):
    """Installation complete. files : bootloader, table, boot_app0, app, midi (chemins)."""
    if run is None:
        run = _default_run(port)
    data = check_image(files["app"])
    version = image_version(data)
    sizes = {k: os.path.getsize(v) for k, v in files.items()}
    if sizes["bootloader"] > PT_ADDR - BOOT_ADDR or sizes["table"] > PT_LEN or sizes["midi"] > MIDI_MAX:
        raise UpdateError("fichiers d'installation incohérents")
    log("installation complète : programme %s, mémoire MIDI %d Ko" % (version, sizes["midi"] // 1024))

    out = run(["flash-id"])
    m = re.search(r"MAC:\s*([0-9a-fA-F:]{17})", out)
    if not m:
        raise UpdateError("carte introuvable sur %s (port, câble ?)" % port)
    mac = m.group(1).lower()
    z = re.search(r"flash size:\s*(\d+)\s*MB", out, re.I)
    if not z or int(z.group(1)) * 1024 * 1024 < FLASH_MIN:
        raise UpdateError("mémoire flash de 4 Mo au moins nécessaire (%s)" % (z.group(0) if z else "taille inconnue"))
    log("carte %s, flash %s Mo" % (mac, z.group(1)))

    os.makedirs(backup_dir, exist_ok=True)
    backup = os.path.join(backup_dir, "carte_complete_%s_%s.bin" % (mac.replace(":", ""), time.strftime("%Y%m%d_%H%M%S")))
    log("sauvegarde de toute la carte (environ 1 min 30)...")
    run(["read-flash", "0x0", hex(FLASH_MIN), backup])
    if not os.path.exists(backup) or os.path.getsize(backup) != FLASH_MIN:
        raise UpdateError("sauvegarde complète impossible, rien n'a été écrit")
    log("carte sauvegardée : %s" % backup)

    parts = [(BOOT_ADDR, files["bootloader"]), (PT_ADDR, files["table"]), (OTA_ADDR, files["boot_app0"]),
             (APP_ADDR, files["app"]), (MIDI_ADDR, files["midi"])]
    log("effacement des réglages, puis écriture (environ 1 min)...")
    run(["erase-region", hex(SET_ADDR), hex(SET_LEN)])
    args = ["write-flash", "--flash-mode", "keep", "--flash-freq", "keep", "--flash-size", "keep"]
    for a, p in parts:
        args += [hex(a), p]
    run(args)
    args = ["verify-flash"]
    for a, p in parts:
        args += [hex(a), p]
    out = run(args)
    if out.lower().count("successful") < len(parts):
        raise UpdateError("vérification incertaine : refaire l'installation")
    log("installation écrite et vérifiée ; la carte redémarre (réglages prudents)")
    return {"mac": mac, "version": version, "backup": backup}

