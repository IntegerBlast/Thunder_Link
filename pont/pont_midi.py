"""Pont MIDI de l'interrupteur (remplace Hairless MIDI<->Serial).  Thunder Link par @CreatyBin (version : src/Config.h)

    python pont_midi.py            interface
    python build.py                -> dist/ThunderLink.exe
"""
try:
    from _version import VERSION  # ecrit par build.py (tools/version.py)
except ImportError:
    try:
        import sys as _sys
        _sys.path.insert(0, __import__("os").path.join(__import__("os").path.dirname(__import__("os").path.abspath(__file__)), "..", "tools"))
        import version as _v
        VERSION = _v.version()
    except Exception:
        VERSION = "?"
SIGNATURE = "Thunder Link %s par @CreatyBin" % VERSION
import json
import os
import sys
import time
import tkinter as tk
from tkinter import ttk

import threading
from tkinter import filedialog, messagebox

import driver
import flasher
import pont_core as core

BG, PANEL, TEXT, MUTED, CYAN, RED, AMBER = "#000000", "#04200f", "#00ff7f", "#40b878", "#21e6ff", "#f00000", "#ffb000"
FONT = ("Consolas", 11)
CONFIG = os.path.join(os.environ.get("APPDATA", "."), "PontMIDI", "config.json")
BACKUPS = os.path.join(os.environ.get("APPDATA", "."), "PontMIDI", "sauvegardes")


def bundled(name):
    """Fichier fourni avec l'exe (dossier firmware), ou a cote des sources."""
    mei = getattr(sys, "_MEIPASS", None)
    cands = [os.path.join(mei, "firmware", name)] if mei else []
    cands.append(os.path.join(os.path.dirname(os.path.abspath(__file__)), "embed", name))
    for p in cands:
        if os.path.exists(p):
            return p
    return None
NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"]


def midi_titles(path):
    """Nombre de titres d'une image de memoire MIDI (en-tete de src/player/MidiPack.h)."""
    with open(path, "rb") as f:
        h = f.read(8)
    return int.from_bytes(h[6:8], "little") if h[:4] == b"IMID" else 0


def load():
    try:
        with open(CONFIG, encoding="utf-8") as f:
            return json.load(f)
    except Exception:
        return {}


def save(cfg):
    try:
        os.makedirs(os.path.dirname(CONFIG), exist_ok=True)
        with open(CONFIG, "w", encoding="utf-8") as f:
            json.dump(cfg, f)
    except Exception:
        pass


def why(st):
    """Ce qui manque pour entendre quelque chose, d'apres l'etat de la carte."""
    if not st:
        return "carte muette (port, câble, carte en flash ?)", AMBER
    if st.get("arret", "0") != "0":
        return "ARRÊT en cours : acquitter sur l'écran", RED
    if st.get("arme", "0") == "0":
        return "aucune bobine armée (écran)", AMBER
    if st.get("marche", "0") == "0":
        return "pas lancé : LANCER sur l'écran", AMBER
    if int(st.get("voix", "0")):
        return "EN JEU", CYAN
    return "prêt, en attente de notes", TEXT


class App:
    def __init__(self, root):
        self.root = root
        self.cfg = load()
        self.bridge = None
        root.title("Thunder Link - pont MIDI")
        root.configure(bg=BG)
        root.minsize(560, 420)
        st = ttk.Style()
        st.theme_use("clam")
        st.configure("TCombobox", fieldbackground=PANEL, background=PANEL, foreground=CYAN, arrowcolor=TEXT)
        root.option_add("*TCombobox*Listbox*Background", PANEL)
        root.option_add("*TCombobox*Listbox*Foreground", CYAN)

        def label(parent, text, fg=TEXT, **kw):
            return tk.Label(parent, text=text, bg=BG, fg=fg, font=FONT, anchor="w", **kw)

        label(root, "> PONT MIDI", CYAN, ).pack(fill="x", padx=12, pady=(10, 0))
        label(root, "dans le logiciel de musique : sortie MIDI « %s ». Pas de redémarrage de la carte." % core.VIRTUAL_NAME + "", MUTED).pack(fill="x", padx=12)

        form = tk.Frame(root, bg=BG)
        form.pack(fill="x", padx=12, pady=10)
        label(form, "Source MIDI").grid(row=0, column=0, sticky="w", pady=3)
        label(form, "Port série").grid(row=1, column=0, sticky="w", pady=3)
        self.midi = ttk.Combobox(form, state="readonly", width=44)
        self.port = ttk.Combobox(form, state="readonly", width=44)
        self.midi.grid(row=0, column=1, sticky="we", padx=8)
        self.port.grid(row=1, column=1, sticky="we", padx=8)
        tk.Button(form, text="ACTUALISER", command=self.refresh, bg=BG, fg=TEXT, font=FONT, relief="solid", bd=1,
                  activebackground=PANEL, activeforeground=TEXT).grid(row=0, column=2, rowspan=2, sticky="ns")
        form.columnconfigure(1, weight=1)

        bar = tk.Frame(root, bg=BG)
        bar.pack(fill="x", padx=12)
        self.go = tk.Button(bar, text="CONNECTER", command=self.toggle, bg=TEXT, fg=BG, font=FONT + ("bold",), relief="flat", padx=18, pady=6)
        self.go.pack(side="left")
        tk.Button(bar, text="COUPER LES NOTES", command=self.notes_off, bg=BG, fg=TEXT, font=FONT, relief="solid", bd=1, padx=12, pady=6).pack(side="left", padx=10)
        self.upd = tk.Button(bar, text="METTRE À JOUR LE BOÎTIER", command=self.update_board, bg=BG, fg=AMBER, font=FONT, relief="solid", bd=1, padx=12, pady=6)
        self.upd.pack(side="right")
        self.updating = False

        self.status = label(root, "", CYAN)
        self.status.pack(fill="x", padx=12, pady=(12, 0))
        self.board = label(root, "", TEXT)
        self.board.pack(fill="x", padx=12)
        self.hint = label(root, "", AMBER)
        self.hint.pack(fill="x", padx=12)
        self.log = tk.Text(root, height=7, bg=PANEL, fg=MUTED, font=("Consolas", 9), relief="flat", state="disabled")
        self.log.pack(fill="both", expand=True, padx=12, pady=10)
        label(root, SIGNATURE, MUTED).pack(side="right", padx=12, pady=(0, 6))

        self.refresh()
        root.protocol("WM_DELETE_WINDOW", self.quit)
        self.tick()
        if driver.present():
            if self.cfg.get("auto"):
                self.toggle()
        else:
            root.after(300, self.offer_driver)

    def offer_driver(self):
        if not driver.bundled():
            # Exe publie : l'installateur de loopMIDI n'est pas inclus, on donne son adresse.
            if messagebox.askyesno("Pilote MIDI absent",
                                   "La sortie « %s » a besoin du pilote virtualMIDI, installé avec loopMIDI "
                                   "(gratuit pour un usage non commercial).\n\n"
                                   "Ouvrir la page de téléchargement ?\n%s\n\n"
                                   "Installer loopMIDI, puis relancer Thunder Link." % (core.VIRTUAL_NAME, driver.PAGE), parent=self.root):
                import webbrowser
                webbrowser.open(driver.PAGE)
            self.say("erreur", "pilote absent : installer loopMIDI puis relancer Thunder Link")
            return
        if not messagebox.askyesno("Pilote MIDI absent",
                                   "La sortie « %s » a besoin du pilote virtualMIDI (celui de loopMIDI).\n\n"
                                   "L'installer maintenant ? L'installateur officiel de loopMIDI, signé par son auteur, "
                                   "est inclus : Windows demandera l'autorisation administrateur." % core.VIRTUAL_NAME, parent=self.root):
            self.say("erreur", "pilote absent : seules les entrées MIDI existantes sont utilisables")
            return
        self.say("info", "installation du pilote...")

        def run():
            err = driver.install()
            self.root.after(0, self.driver_done, err)
        threading.Thread(target=run, daemon=True).start()

    def driver_done(self, err):
        if err:
            self.say("erreur", "pilote : " + err)
            return
        self.say("info", "pilote installé (loopMIDI peut rester fermé)")
        self.refresh()
        if self.cfg.get("auto"):
            self.toggle()

    def say(self, kind, text):
        self.root.after(0, self._say, kind, text)

    def _say(self, kind, text):
        self.log.configure(state="normal")
        self.log.insert("end", time.strftime("%H:%M:%S ") + ("! " if kind == "erreur" else "") + text + "\n")
        self.log.see("end")
        self.log.configure(state="disabled")

    def refresh(self):
        inputs = core.sources()
        self.midi["values"] = inputs
        self.midi.set(core.default_midi(inputs, self.cfg.get("source", "")))
        ports = core.serial_ports()
        self.port["values"] = ["%s  %s" % p for p in ports]
        want = self.cfg.get("port", "")
        pick = next((i for i, p in enumerate(ports) if p[0] == want), 0 if ports else None)
        if pick is not None:
            self.port.current(pick)

    def toggle(self):
        if self.bridge:
            self.bridge.stop()
            self.bridge = None
            self.cfg["auto"] = False
            save(self.cfg)
            self.say("info", "déconnecté (notes coupées)")
            return
        midi, port = self.midi.get(), self.port.get().split("  ")[0]
        if midi == core.VIRTUAL_LABEL and not driver.present():
            self.offer_driver()
            return
        if not midi or not port:
            self.say("erreur", "choisir l'entrée MIDI et le port")
            return
        self.cfg.update(source=midi, port=port, auto=True)
        save(self.cfg)
        self.bridge = core.Bridge(midi, port, on_event=self.say)
        self.bridge.start()

    def update_board(self):
        """Programme du boitier : version fournie avec Thunder Link, ou un fichier .bin."""
        if self.updating:
            return
        port = self.port.get().split("  ")[0]
        if not port:
            self.say("erreur", "choisir le port série du boîtier")
            return
        app = bundled("thunderlink_app.bin")
        table = bundled("partitions_avec_midi.bin")
        if not table:
            self.say("erreur", "table de partitions de référence absente de Thunder Link")
            return
        ver = "?"
        if app:
            with open(app, "rb") as f:
                ver = flasher.image_version(f.read())
            pick = messagebox.askyesnocancel("Mettre à jour le boîtier",
                                             "Installer la version %s fournie avec Thunder Link ?\n\n"
                                             "Oui : version %s.   Non : choisir un autre fichier .bin.   Annuler : rien." % (ver, ver), parent=self.root)
            if pick is None:
                return
            if pick is False:
                app = None
        if not app:
            app = filedialog.askopenfilename(parent=self.root, title="Programme du boîtier (.bin)", filetypes=[("Programme ESP32", "*.bin")])
            if not app:
                return
            try:
                ver = flasher.image_version(flasher.check_image(app))
            except flasher.UpdateError as e:
                self.say("erreur", str(e))
                return
        if not messagebox.askokcancel("Avant la mise à jour",
                                      "Version %s sur %s.\n\n"
                                      "- Bobines DÉBRANCHÉES.\n"
                                      "- Le boîtier va redémarrer : tout sera désarmé, ontime à 0.\n"
                                      "- Ses réglages sont sauvegardés sur ce PC avant l'écriture.\n"
                                      "- Ne pas débrancher le câble pendant environ 30 s." % (ver, port), icon="warning", parent=self.root):
            return
        was = self.bridge is not None
        if self.bridge:
            self.bridge.stop()  # libere le port (notes coupees)
            self.bridge = None
        self.updating = True
        self.upd.configure(text="MISE À JOUR...", state="disabled")
        self.say("info", "mise à jour du boîtier sur %s" % port)

        def run():
            try:
                r = flasher.update(port, app, table, BACKUPS, log=lambda t: self.say("info", t))
                self.root.after(0, self.update_done, None, r, was)
            except flasher.TableMismatch as e:
                self.root.after(0, self.offer_install, str(e), port, app, table, was)
            except flasher.UpdateError as e:
                self.root.after(0, self.update_done, str(e), None, was)
            except Exception as e:
                self.root.after(0, self.update_done, "%s : %s" % (e.__class__.__name__, e), None, was)
        threading.Thread(target=run, daemon=True).start()

    def offer_install(self, why, port, app, table, was):
        """Carte neuve (ou autre installation) : installation complete, sur confirmation."""
        files = {"bootloader": bundled("bootloader.bin"), "table": table, "boot_app0": bundled("boot_app0.bin"),
                 "app": app, "midi": bundled("midi_memoire.bin")}
        if not all(files.values()):
            self.update_done("fichiers d'installation absents de Thunder Link", None, was)
            return
        self.say("info", why)
        if not messagebox.askokcancel("Installation complète",
                                      "Cette carte n'a pas encore Thunder Link (carte neuve, ou autre programme).\n\n"
                                      "Installation complète : chargeur, table, programme et mémoire MIDI (%d titres).\n"
                                      "- Toute la carte est d'abord sauvegardée sur ce PC (4 Mo).\n"
                                      "- Les réglages repartent des valeurs prudentes (un profil « Prudent »).\n"
                                      "- Environ 3 minutes, ne pas débrancher le câble.\n\n"
                                      "Continuer ?" % midi_titles(files["midi"]), icon="warning", parent=self.root):
            self.update_done("installation complète annulée, rien n'a été écrit", None, was)
            return

        def run():
            try:
                r = flasher.install(port, files, BACKUPS, log=lambda t: self.say("info", t))
                self.root.after(0, self.update_done, None, r, was)
            except flasher.UpdateError as e:
                self.root.after(0, self.update_done, str(e), None, was)
            except Exception as e:
                self.root.after(0, self.update_done, "%s : %s" % (e.__class__.__name__, e), None, was)
        threading.Thread(target=run, daemon=True).start()

    def update_done(self, err, r, was):
        self.updating = False
        self.upd.configure(text="METTRE À JOUR LE BOÎTIER", state="normal")
        if err:
            self.say("erreur", "mise à jour : " + err)
            messagebox.showerror("Mise à jour", err, parent=self.root)
        else:
            self.say("info", "boîtier %s en version %s" % (r["mac"], r["version"]))
            messagebox.showinfo("Mise à jour", "Boîtier à jour : version %s.\nRéglages sauvegardés dans :\n%s" % (r["version"], r["backup"]), parent=self.root)
        if was:
            self.root.after(3000, self.toggle)  # le temps que la carte redemarre

    def notes_off(self):
        if self.bridge:
            self.bridge.all_notes_off()
            self.say("info", "toutes les notes coupées")

    def tick(self):
        b = self.bridge
        if b:
            self.go.configure(text="DÉCONNECTER", bg=BG, fg=TEXT, relief="solid", bd=1)
            self.status.configure(text="%s   %s -> %s   %d messages%s" % (b.status, b.midi_name, b.port, b.messages,
                                                                             "   %d perdus" % b.dropped if b.dropped else ""))
            st = b.state if time.time() - b.state_time < 5 else {}
            if st:
                self.board.configure(text="carte : armées %s   %s   voix %s   octets reçus %s" % (
                    bin(int(st.get("arme", "0"), 16)).count("1"), "LANCÉ" if st.get("marche") == "1" else "arrêtée", st.get("voix", "?"), st.get("usb", "?")))
            else:
                self.board.configure(text="carte : pas de réponse")
            text, col = why(st)
            self.hint.configure(text=text, fg=col)
        else:
            self.go.configure(text="CONNECTER", bg=TEXT, fg=BG, relief="flat")
            self.status.configure(text="ARRÊTÉ")
            self.board.configure(text="")
            self.hint.configure(text="")
        self.root.after(300, self.tick)

    def quit(self):
        if self.bridge:
            self.bridge.stop()  # coupe les notes et ferme proprement
        self.root.destroy()


def main():
    try:  # net sur les ecrans a mise a l'echelle
        import ctypes
        ctypes.windll.shcore.SetProcessDpiAwareness(1)
    except Exception:
        pass
    if "--selftest" in sys.argv:  # verification de l'exe construit
        p = driver.bundled()
        with open(sys.argv[-1], "w", encoding="utf-8") as f:
            f.write("installateur=%s verif=%s pilote=%s\n" % (bool(p), (driver.verify(p) or "ok") if p else "-", driver.present()))
            app, table = bundled("thunderlink_app.bin"), bundled("partitions_avec_midi.bin")
            f.write("installation=%s\n" % all(bundled(n) for n in ("bootloader.bin", "boot_app0.bin", "midi_memoire.bin")))
            try:
                import esptool
                et = esptool.__version__
            except Exception as e:
                et = "absent (%s)" % e
            f.write("programme=%s version=%s table=%s esptool=%s signature=%s\n" % (
                bool(app), flasher.image_version(open(app, "rb").read()) if app else "-", bool(table), et, SIGNATURE))
        return
    root = tk.Tk()
    App(root)
    if "--capture" in sys.argv:  # pour la documentation
        root.after(2500, lambda: (root.update(), __import__("PIL.ImageGrab").ImageGrab.grab(
            (root.winfo_rootx(), root.winfo_rooty(), root.winfo_rootx() + root.winfo_width(), root.winfo_rooty() + root.winfo_height())).save(sys.argv[-1]), root.destroy()))
    root.mainloop()


if __name__ == "__main__":
    main()
