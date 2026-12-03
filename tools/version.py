"""Numero de version a partir de git : FW_BASE (src/Config.h) + nombre de commits.

    python tools/version.py      -> ecrit src/Version.h (#define FW_BUILD "123"), a lancer avant
                                    chaque compilation ; "+" si des changements ne sont pas commites.
                                    Si tools/build.txt existe (copie publiee), son numero remplace le calcul.
Importable : version() -> "1.6.123" (meme calcul), pour les guides et le pont PC.
"""
import os
import re
import subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)


def base():
    with open(os.path.join(ROOT, "src", "Config.h"), encoding="utf-8") as f:
        return re.search(r'#define FW_BASE "([^"]+)"', f.read()).group(1)


def build():
    # Copie publiee : numero fige au moment de la publication.
    fixed = os.path.join(ROOT, "tools", "build.txt")
    if os.path.exists(fixed):
        return open(fixed, encoding="utf-8").read().strip() or "0"
    try:
        n = subprocess.run(["git", "rev-list", "--count", "HEAD"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
        # Les PDF sont produits par les guides eux-memes : ils ne comptent pas.
        dirty = subprocess.run(["git", "status", "--porcelain", "--untracked-files=no", "--", ".", ":!docs/*.pdf"], cwd=ROOT, capture_output=True, text=True, check=True).stdout.strip()
        return n + ("+" if dirty else "")
    except Exception:
        return "0"


def version():
    return "%s.%s" % (base(), build())


if __name__ == "__main__":
    b = build()
    path = os.path.join(ROOT, "src", "Version.h")
    text = '// Genere par tools/version.py (nombre de commits git) : ne pas modifier.\n#pragma once\n#define FW_BUILD "%s"\n' % b
    old = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
    if old != text:
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(text)
    print("%s.%s" % (base(), b))
