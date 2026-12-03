"""Construit le ThunderLink.exe a publier (Releases), depuis ce dossier.

    python tools/construire_exe.py [--cli CHEMIN/arduino-cli.exe] [--config FICHIER.yaml]

1. refuse si l'arret d'urgence est desactive (ESTOP_FITTED 0 dans src/Config.h) ;
2. numero de version (tools/version.py) ;
3. compile le programme du boitier avec le core esp32 3.3.0, sans chemins locaux dans le binaire
   (-fmacro-prefix-map : sinon __FILE__ y grave le dossier, donc le nom d'utilisateur Windows) ;
4. copie programme, table, chargeur et boot_app0 dans firmware/ ;
5. python pont/build.py --public : sans l'installateur de loopMIDI ; memoire MIDI = firmware/midi_public.bin
   (titres du domaine public, tools/midi_public.py), sinon vide ;
6. controle : ni nom d'utilisateur ni installateur de loopMIDI dans l'exe.
Resultat : pont/dist/ThunderLink.exe.
--cli : arduino-cli (par defaut celui du PATH ; l'IDE Arduino 2 en contient un dans
        resources/app/lib/backend/resources). --config : fichier de configuration d'arduino-cli.
"""
import os
import re
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
CORE = "3.3.0"


def run(cmd, **kw):
    r = subprocess.run(cmd, capture_output=True, text=True, encoding="utf-8", errors="replace", **kw)
    if r.returncode:
        sys.exit("ECHEC : %s\n%s%s" % (" ".join(cmd), r.stdout[-4000:], r.stderr[-4000:]))
    return r.stdout


def main(args):
    cli, cfg = "arduino-cli", []
    if "--cli" in args:
        cli = args[args.index("--cli") + 1]
    if "--config" in args:
        cfg = ["--config-file", args[args.index("--config") + 1]]
    base = cli if os.path.exists(cli) else shutil.which(cli)
    if not base:
        sys.exit("ECHEC : arduino-cli introuvable (--cli CHEMIN)")
    cli = [base] + cfg

    with open(os.path.join(ROOT, "src", "Config.h"), encoding="utf-8") as f:
        if not re.search(r"#define ESTOP_FITTED 1\b", f.read()):
            sys.exit("ECHEC : ESTOP_FITTED n'est pas a 1 dans src/Config.h : pas d'exe a publier")
    if "esp32:esp32" not in run(cli + ["core", "list"]) or not re.search(r"esp32:esp32\s+%s\b" % re.escape(CORE), run(cli + ["core", "list"])):
        sys.exit("ECHEC : core esp32 %s absent (la 4.0.0 ne compile pas) :\n  arduino-cli core install esp32:esp32@%s" % (CORE, CORE))
    data = run(cli + ["config", "get", "directories.data"]).strip()
    version = run([sys.executable, os.path.join(HERE, "version.py")]).strip()
    print("version", version)

    # Chemins locaux remplaces dans __FILE__ (barres obliques et inverses, les deux sont vus).
    maps = []
    for path, repl in ((ROOT, "thunderlink"), (data, "arduino15")):
        for p in {path, path.replace("\\", "/"), path.replace("/", "\\")}:
            maps.append("-fmacro-prefix-map=%s=%s" % (p, repl))
    flags = " ".join(maps)
    with tempfile.TemporaryDirectory() as tmp:
        out = os.path.join(tmp, "out")
        print(run(cli + ["compile", "--fqbn", "esp32:esp32:esp32", "--build-path", os.path.join(tmp, "build"), "--output-dir", out,
                         "--build-property", "compiler.c.extra_flags=" + flags,
                         "--build-property", "compiler.cpp.extra_flags=" + flags, ROOT]).strip().splitlines()[-2])
        fw = os.path.join(ROOT, "firmware")
        os.makedirs(fw, exist_ok=True)
        name = os.path.basename(ROOT)
        copies = {"%s.ino.bin" % name: "Interrupteur_V2_thunderlink_%s_app.bin" % version,
                  "%s.ino.partitions.bin" % name: "partitions_avec_midi.bin",
                  "%s.ino.bootloader.bin" % name: "bootloader.bin"}
        for src, dst in copies.items():
            shutil.copyfile(os.path.join(out, src), os.path.join(fw, dst))
    shutil.copyfile(os.path.join(data, "packages", "esp32", "hardware", "esp32", CORE, "tools", "partitions", "boot_app0.bin"),
                    os.path.join(fw, "boot_app0.bin"))

    user = os.path.basename(os.path.expanduser("~")).encode()
    app = open(os.path.join(fw, "Interrupteur_V2_thunderlink_%s_app.bin" % version), "rb").read()
    left = sorted(set(m.decode("latin-1") for m in re.findall(rb"[ -~]{0,60}" + re.escape(user) + rb"[ -~]{0,30}", app)))
    if left:
        sys.exit("ECHEC : nom d'utilisateur encore dans le programme :\n  " + "\n  ".join(left))
    print("programme sans chemin local")

    run([sys.executable, os.path.join(ROOT, "pont", "build.py"), "--public"], cwd=os.path.join(ROOT, "pont"))
    exe = os.path.join(ROOT, "pont", "dist", "ThunderLink.exe")

    # Controle de l'exe : contenu decompresse de l'archive PyInstaller.
    from PyInstaller.archive.readers import CArchiveReader
    arc = CArchiveReader(exe)
    names = list(arc.toc)
    if any("loopmidisetup" in n.lower() for n in names):
        sys.exit("ECHEC : l'installateur de loopMIDI est dans l'exe")
    midi = arc.extract(next(n for n in names if n.replace("\\", "/").endswith("firmware/midi_memoire.bin")))
    pub = os.path.join(ROOT, "firmware", "midi_public.bin")
    want = open(pub, "rb").read() if os.path.exists(pub) else b"IMID" + bytes([1, 0, 0, 0])
    if midi != want:
        sys.exit("ECHEC : la memoire MIDI de l'exe n'est pas la memoire publique")
    titles = int.from_bytes(midi[6:8], "little")
    for n in names:
        d = arc.extract(n)
        if isinstance(d, bytes) and (user in d or user.decode().encode("utf-16-le") in d):
            sys.exit("ECHEC : nom d'utilisateur dans %s" % n)
    print("exe pret : %s (%d Mo, version %s) : sans loopMIDI, %d titres MIDI du domaine public, sans chemin local"
          % (exe, os.path.getsize(exe) // 1000000, version, titles))


if __name__ == "__main__":
    main(sys.argv[1:])
