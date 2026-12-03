"""Pilote teVirtualMIDI : detection et installation par l'installateur officiel de loopMIDI,
embarque dans ThunderLink.exe (usage personnel ; loopMIDI est gratuit pour un usage non commercial)."""
import os
import subprocess
import sys

SETUP = "loopMIDISetup.exe"
SHA256 = "86DB060B586B57DBEEAAB32412602A9DD7F9E4298AB7586E667B7E7DBCF60ED6"
URL = "https://www.tobias-erichsen.de/wp-content/uploads/2020/01/loopMIDISetup_1_0_16_27.zip"
PAGE = "https://www.tobias-erichsen.de/software/loopmidi.html"  # exe publie : installateur non inclus
NO_WINDOW = 0x08000000


def present():
    sysdir = os.path.join(os.environ.get("SystemRoot", r"C:\Windows"), "System32")
    return os.path.exists(os.path.join(sysdir, "teVirtualMIDI64.dll"))


def bundled():
    base = getattr(sys, "_MEIPASS", os.path.join(os.path.dirname(os.path.abspath(__file__)), "vendor"))
    p = os.path.join(base, SETUP)
    return p if os.path.exists(p) else ""


def _ps(cmd):
    r = subprocess.run(["powershell", "-NoProfile", "-NonInteractive", "-Command", cmd],
                       capture_output=True, text=True, creationflags=NO_WINDOW)
    return r.stdout.strip()


def verify(path):
    """Empreinte connue ET signature Authenticode valide de Tobias Erichsen."""
    import hashlib
    h = hashlib.sha256(open(path, "rb").read()).hexdigest().upper()
    if h != SHA256:
        return "empreinte inattendue"
    out = _ps("$s=Get-AuthenticodeSignature -LiteralPath '%s'; $s.Status.ToString() + '|' + $s.SignerCertificate.Subject" % path.replace("'", "''"))
    if not out.startswith("Valid|") or "CN=Tobias Erichsen" not in out:
        return "signature invalide (%s)" % out[:60]
    return ""


def install():
    """Lance l'installateur (demande administrateur) et attend. Renvoie '' si le pilote est la."""
    p = bundled()
    if not p:
        return "installateur absent de Thunder Link"
    err = verify(p)
    if err:
        return err
    _ps("Start-Process -FilePath '%s' -Verb RunAs -Wait" % p.replace("'", "''"))
    return "" if present() else "pilote toujours absent (installation annulée ?)"
