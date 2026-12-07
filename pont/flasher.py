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
        raise UpdateError("this file is not an ESP32 firmware")
    if len(data) > APP_MAX:
        raise UpdateError("firmware too large (%d bytes, %d at most)" % (len(data), APP_MAX))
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
                        raise UpdateError(out.getvalue().strip().splitlines()[-1] if out.getvalue().strip() else "esptool: failed")
                except Exception as e:  # FatalError, port occupe...
                    raise UpdateError(str(e) or e.__class__.__name__)
            return out.getvalue()

    data = check_image(app_path)
    version = image_version(data)
    with open(table_path, "rb") as f:
        table = f.read()
    log("firmware: %s (%d bytes)" % (version, len(data)))

    out = run(["read-mac"])
    m = re.search(r"MAC:\s*([0-9a-fA-F:]{17})", out)
    if not m:
        raise UpdateError("board not found on %s (port, cable?)" % port)
    mac = m.group(1).lower()
    log("board %s" % mac)

    with tempfile.TemporaryDirectory() as tmp:
        pt = os.path.join(tmp, "table.bin")
        run(["read-flash", hex(PT_ADDR), hex(PT_LEN), pt])
        with open(pt, "rb") as f:
            got = f.read()
        if got[:len(table)] != table:
            raise TableMismatch("different partition table (new board?): full installation needed, nothing was written")
        log("partition table: OK")

    os.makedirs(backup_dir, exist_ok=True)
    backup = os.path.join(backup_dir, "reglages_%s_%s.bin" % (mac.replace(":", ""), time.strftime("%Y%m%d_%H%M%S")))
    run(["read-flash", hex(SET_ADDR), hex(SET_LEN), backup])
    if not os.path.exists(backup) or os.path.getsize(backup) != SET_LEN:
        raise UpdateError("settings backup failed, nothing was written")
    log("settings backed up: %s" % backup)

    log("writing the firmware (about 20 s)...")
    run(["write-flash", hex(APP_ADDR), app_path])
    out = run(["verify-flash", hex(APP_ADDR), app_path])
    if "successful" not in out.lower():
        raise UpdateError("verification uncertain: run the update again")
    log("firmware written and verified; the board restarts (all disarmed)")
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
                    raise UpdateError(out.getvalue().strip().splitlines()[-1] if out.getvalue().strip() else "esptool: failed")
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
        raise UpdateError("inconsistent installation files")
    log("full installation: firmware %s, MIDI memory %d KB" % (version, sizes["midi"] // 1024))

    out = run(["flash-id"])
    m = re.search(r"MAC:\s*([0-9a-fA-F:]{17})", out)
    if not m:
        raise UpdateError("board not found on %s (port, cable?)" % port)
    mac = m.group(1).lower()
    z = re.search(r"flash size:\s*(\d+)\s*MB", out, re.I)
    if not z or int(z.group(1)) * 1024 * 1024 < FLASH_MIN:
        raise UpdateError("at least 4 MB of flash needed (%s)" % (z.group(0) if z else "unknown size"))
    log("board %s, flash %s MB" % (mac, z.group(1)))

    os.makedirs(backup_dir, exist_ok=True)
    backup = os.path.join(backup_dir, "carte_complete_%s_%s.bin" % (mac.replace(":", ""), time.strftime("%Y%m%d_%H%M%S")))
    log("backing up the whole board (about 1 min 30)...")
    run(["read-flash", "0x0", hex(FLASH_MIN), backup])
    if not os.path.exists(backup) or os.path.getsize(backup) != FLASH_MIN:
        raise UpdateError("full backup failed, nothing was written")
    log("board backed up: %s" % backup)

    parts = [(BOOT_ADDR, files["bootloader"]), (PT_ADDR, files["table"]), (OTA_ADDR, files["boot_app0"]),
             (APP_ADDR, files["app"]), (MIDI_ADDR, files["midi"])]
    log("erasing the settings, then writing (about 1 min)...")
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
        raise UpdateError("verification uncertain: run the installation again")
    log("installation written and verified; the board restarts (safe settings)")
    return {"mac": mac, "version": version, "backup": backup}

