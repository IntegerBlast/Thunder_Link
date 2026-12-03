"""Construit dist/ThunderLink.exe (un seul fichier, sans console), avec l'installateur officiel de loopMIDI
(telecharge si absent, empreinte verifiee), le programme du boitier de cette version et esptool.
    pip install pyinstaller python-rtmidi pyserial esptool
    python build.py              usage personnel : loopMIDI et firmware/midi_memoire.bin inclus
    python build.py --public     exe a publier : SANS l'installateur de loopMIDI (l'exe donne le lien de
                                 telechargement), memoire MIDI publique (firmware/midi_public.bin, sinon vide), et refus si le programme du boitier
                                 a ete compile avec l'arret d'urgence desactive (ESTOP_FITTED 0)."""
import hashlib
import io
import os
import urllib.request
import zipfile

import sys

import PyInstaller.__main__

import driver

PUBLIC = "--public" in sys.argv[1:]
here = os.path.dirname(os.path.abspath(__file__))
setup = os.path.join(here, "vendor", driver.SETUP)
if PUBLIC:
    pass
elif not os.path.exists(setup):
    os.makedirs(os.path.dirname(setup), exist_ok=True)
    data = urllib.request.urlopen(urllib.request.Request(driver.URL, headers={"User-Agent": "Mozilla/5.0"})).read()
    with zipfile.ZipFile(io.BytesIO(data)) as z, open(setup, "wb") as f:
        f.write(z.read(driver.SETUP))
if not PUBLIC:
    assert hashlib.sha256(open(setup, "rb").read()).hexdigest().upper() == driver.SHA256, "installateur loopMIDI inattendu"
import sys as _sys
_sys.path.insert(0, os.path.join(here, "..", "tools"))
import version as _version_mod
_v = _version_mod.version()
with open(os.path.join(here, "_version.py"), "w", encoding="utf-8") as _f:
    _f.write('VERSION = "%s"\n' % _v)
# Programme du boitier fourni avec l'exe : celui de cette version (compiler avant), et la table attendue.
import shutil as _sh
fw = os.path.join(here, "..", "firmware")
app = os.path.join(fw, "Interrupteur_V2_thunderlink_%s_app.bin" % _v)
table = os.path.join(fw, "partitions_avec_midi.bin")
assert os.path.exists(app), "programme %s absent : compiler (tools/version.py puis arduino-cli) et copier dans firmware/" % app
assert os.path.exists(table), "firmware/partitions_avec_midi.bin absent"
if PUBLIC:
    # Texte de l'aide a l'ecran (src/ui/UI.cpp) present seulement si le programme a ete compile avec
    # ESTOP_FITTED 0 (la page web, elle, contient toujours « E-STOP DESACTIVE »).
    assert b"(ESTOP_FITTED 0 dans Config.h)" not in open(app, "rb").read(), \
        "programme compile avec l'arret d'urgence desactive (ESTOP_FITTED 0) : pas de publication"
emb = os.path.join(here, "embed")
if os.path.isdir(emb):
    _sh.rmtree(emb)  # rien d'une construction precedente (memoire MIDI personnelle...)
os.makedirs(emb, exist_ok=True)
_sh.copyfile(app, os.path.join(emb, "thunderlink_app.bin"))
_sh.copyfile(table, os.path.join(emb, "partitions_avec_midi.bin"))
# Installation complete (carte neuve) : chargeur, selecteur de demarrage, memoire MIDI.
extra = []
for name in ("bootloader.bin", "boot_app0.bin", "midi_memoire.bin"):
    if PUBLIC and name == "midi_memoire.bin":
        # Seulement les titres du domaine public (tools/midi_public.py), sinon memoire vide (0 titre).
        pub = os.path.join(fw, "midi_public.bin")
        if os.path.exists(pub):
            _sh.copyfile(pub, os.path.join(emb, name))
        else:
            with open(os.path.join(emb, name), "wb") as f:
                f.write(b"IMID" + (1).to_bytes(2, "little") + (0).to_bytes(2, "little"))
    else:
        src = os.path.join(fw, name)
        assert os.path.exists(src), "firmware/%s absent" % name
        _sh.copyfile(src, os.path.join(emb, name))
    extra += ["--add-data", os.path.join(emb, name) + os.pathsep + "firmware"]
PyInstaller.__main__.run([os.path.join(here, "pont_midi.py"), "--onefile", "--windowed", "--name", "ThunderLink", "--noconfirm",
                          ] + ([] if PUBLIC else ["--add-binary", setup + os.pathsep + "."]) + [
                          "--add-data", os.path.join(emb, "thunderlink_app.bin") + os.pathsep + "firmware",
                          "--add-data", os.path.join(emb, "partitions_avec_midi.bin") + os.pathsep + "firmware",
                          "--collect-all", "esptool", "--hidden-import", "flasher"] + extra + [
                          "--distpath", os.path.join(here, "dist"), "--workpath", os.path.join(here, "build"), "--specpath", os.path.join(here, "build")])

# Livraison : l'exe a la racine du projet, et une copie zippee dans docs (remplacees a chaque fois).
import zipfile as _zf
exe = os.path.join(here, "dist", "ThunderLink.exe")
root = os.path.join(here, "..")
try:
    _sh.copyfile(exe, os.path.join(root, "ThunderLink.exe"))
    print("copie : ThunderLink.exe (racine)")
except PermissionError:
    print("!! ThunderLink.exe (racine) est ouvert : fermer Thunder Link puis relancer build.py")
z = os.path.join(root, "docs", "ThunderLink.zip")
tmp = z + ".tmp"
with _zf.ZipFile(tmp, "w", _zf.ZIP_DEFLATED) as zf:
    zf.write(exe, "ThunderLink.exe")
os.replace(tmp, z)
print("copie : docs/ThunderLink.zip")
print("construit : %s, version %s%s" % (exe, _v, " (PUBLICATION : sans loopMIDI, memoire MIDI publique)" if PUBLIC else " (usage personnel : ne pas publier)"))
