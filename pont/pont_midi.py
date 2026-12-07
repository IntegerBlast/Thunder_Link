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
        return "board silent (port, cable, board being flashed?)", AMBER
    if st.get("arret", "0") != "0":
        return "STOP active: acknowledge on the screen", RED
    if st.get("arme", "0") == "0":
        return "no coil armed (screen)", AMBER
    if st.get("marche", "0") == "0":
        return "not started: START on the screen", AMBER
    if int(st.get("voix", "0")):
        return "PLAYING", CYAN
    return "ready, waiting for notes", TEXT


class App:
    def __init__(self, root):
        self.root = root
        self.cfg = load()
        self.bridge = None
        root.title("Thunder Link - MIDI bridge")
        root.configure(bg=BG)
        root.minsize(560, 420)
        st = ttk.Style()
        st.theme_use("clam")
        st.configure("TCombobox", fieldbackground=PANEL, background=PANEL, foreground=CYAN, arrowcolor=TEXT)
        root.option_add("*TCombobox*Listbox*Background", PANEL)
        root.option_add("*TCombobox*Listbox*Foreground", CYAN)

        def label(parent, text, fg=TEXT, **kw):
            return tk.Label(parent, text=text, bg=BG, fg=fg, font=FONT, anchor="w", **kw)

        label(root, "> MIDI BRIDGE", CYAN, ).pack(fill="x", padx=12, pady=(10, 0))
        label(root, "in your music software: MIDI output \"%s\". The board does not restart." % core.VIRTUAL_NAME + "", MUTED).pack(fill="x", padx=12)

        form = tk.Frame(root, bg=BG)
        form.pack(fill="x", padx=12, pady=10)
        label(form, "MIDI source").grid(row=0, column=0, sticky="w", pady=3)
        label(form, "Serial port").grid(row=1, column=0, sticky="w", pady=3)
        self.midi = ttk.Combobox(form, state="readonly", width=44)
        self.port = ttk.Combobox(form, state="readonly", width=44)
        self.midi.grid(row=0, column=1, sticky="we", padx=8)
        self.port.grid(row=1, column=1, sticky="we", padx=8)
        tk.Button(form, text="REFRESH", command=self.refresh, bg=BG, fg=TEXT, font=FONT, relief="solid", bd=1,
                  activebackground=PANEL, activeforeground=TEXT).grid(row=0, column=2, rowspan=2, sticky="ns")
        form.columnconfigure(1, weight=1)

        bar = tk.Frame(root, bg=BG)
        bar.pack(fill="x", padx=12)
        self.go = tk.Button(bar, text="CONNECT", command=self.toggle, bg=TEXT, fg=BG, font=FONT + ("bold",), relief="flat", padx=18, pady=6)
        self.go.pack(side="left")
        tk.Button(bar, text="ALL NOTES OFF", command=self.notes_off, bg=BG, fg=TEXT, font=FONT, relief="solid", bd=1, padx=12, pady=6).pack(side="left", padx=10)
        self.upd = tk.Button(bar, text="UPDATE THE INTERRUPTER", command=self.update_board, bg=BG, fg=AMBER, font=FONT, relief="solid", bd=1, padx=12, pady=6)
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
            if messagebox.askyesno("MIDI driver missing",
                                   "The \"%s\" output needs the virtualMIDI driver, installed with loopMIDI "
                                   "(free for non-commercial use).\n\n"
                                   "Open the download page?\n%s\n\n"
                                   "Install loopMIDI, then restart Thunder Link." % (core.VIRTUAL_NAME, driver.PAGE), parent=self.root):
                import webbrowser
                webbrowser.open(driver.PAGE)
            self.say("erreur", "driver missing: install loopMIDI, then restart Thunder Link")
            return
        if not messagebox.askyesno("MIDI driver missing",
                                   "The \"%s\" output needs the virtualMIDI driver (loopMIDI's).\n\n"
                                   "Install it now? The official loopMIDI installer, signed by its author, "
                                   "is included: Windows will ask for administrator permission." % core.VIRTUAL_NAME, parent=self.root):
            self.say("erreur", "driver missing: only existing MIDI inputs can be used")
            return
        self.say("info", "installing the driver...")

        def run():
            err = driver.install()
            self.root.after(0, self.driver_done, err)
        threading.Thread(target=run, daemon=True).start()

    def driver_done(self, err):
        if err:
            self.say("erreur", "driver: " + err)
            return
        self.say("info", "driver installed (loopMIDI can stay closed)")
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
            self.say("info", "disconnected (notes off)")
            return
        midi, port = self.midi.get(), self.port.get().split("  ")[0]
        if midi == core.VIRTUAL_LABEL and not driver.present():
            self.offer_driver()
            return
        if not midi or not port:
            self.say("erreur", "choose the MIDI input and the port")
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
            self.say("erreur", "choose the interrupter's serial port")
            return
        app = bundled("thunderlink_app.bin")
        table = bundled("partitions_avec_midi.bin")
        if not table:
            self.say("erreur", "reference partition table missing from Thunder Link")
            return
        ver = "?"
        if app:
            with open(app, "rb") as f:
                ver = flasher.image_version(f.read())
            pick = messagebox.askyesnocancel("Update the interrupter",
                                             "Install version %s, included with Thunder Link?\n\n"
                                             "Yes: version %s.   No: choose another .bin file.   Cancel: nothing." % (ver, ver), parent=self.root)
            if pick is None:
                return
            if pick is False:
                app = None
        if not app:
            app = filedialog.askopenfilename(parent=self.root, title="Interrupter firmware (.bin)", filetypes=[("ESP32 firmware", "*.bin")])
            if not app:
                return
            try:
                ver = flasher.image_version(flasher.check_image(app))
            except flasher.UpdateError as e:
                self.say("erreur", str(e))
                return
        if not messagebox.askokcancel("Before the update",
                                      "Version %s on %s.\n\n"
                                      "- Coils DISCONNECTED.\n"
                                      "- The interrupter will restart: everything disarmed, ontime at 0.\n"
                                      "- Its settings are backed up on this PC before writing.\n"
                                      "- Do not unplug the cable for about 30 s." % (ver, port), icon="warning", parent=self.root):
            return
        was = self.bridge is not None
        if self.bridge:
            self.bridge.stop()  # libere le port (notes coupees)
            self.bridge = None
        self.updating = True
        self.upd.configure(text="UPDATING...", state="disabled")
        self.say("info", "updating the interrupter on %s" % port)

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
            self.update_done("installation files missing from Thunder Link", None, was)
            return
        self.say("info", why)
        if not messagebox.askokcancel("Full installation",
                                      "This board does not have Thunder Link yet (new board, or another program).\n\n"
                                      "Full installation: bootloader, table, firmware and MIDI memory (%d songs).\n"
                                      "- The whole board is first backed up on this PC (4 MB).\n"
                                      "- Settings start from safe values (one \"Prudent\" profile).\n"
                                      "- About 3 minutes, do not unplug the cable.\n\n"
                                      "Continue?" % midi_titles(files["midi"]), icon="warning", parent=self.root):
            self.update_done("full installation cancelled, nothing was written", None, was)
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
        self.upd.configure(text="UPDATE THE INTERRUPTER", state="normal")
        if err:
            self.say("erreur", "update: " + err)
            messagebox.showerror("Update", err, parent=self.root)
        else:
            self.say("info", "interrupter %s at version %s" % (r["mac"], r["version"]))
            messagebox.showinfo("Update", "Interrupter up to date: version %s.\nSettings backed up in:\n%s" % (r["version"], r["backup"]), parent=self.root)
        if was:
            self.root.after(3000, self.toggle)  # le temps que la carte redemarre

    def notes_off(self):
        if self.bridge:
            self.bridge.all_notes_off()
            self.say("info", "all notes off")

    def tick(self):
        b = self.bridge
        if b:
            self.go.configure(text="DISCONNECT", bg=BG, fg=TEXT, relief="solid", bd=1)
            self.status.configure(text="%s   %s -> %s   %d messages%s" % (b.status, b.midi_name, b.port, b.messages,
                                                                             "   %d lost" % b.dropped if b.dropped else ""))
            st = b.state if time.time() - b.state_time < 5 else {}
            if st:
                self.board.configure(text="board: armed %s   %s   voices %s   bytes received %s" % (
                    bin(int(st.get("arme", "0"), 16)).count("1"), "STARTED" if st.get("marche") == "1" else "stopped", st.get("voix", "?"), st.get("usb", "?")))
            else:
                self.board.configure(text="board: no answer")
            text, col = why(st)
            self.hint.configure(text=text, fg=col)
        else:
            self.go.configure(text="CONNECT", bg=TEXT, fg=BG, relief="flat")
            self.status.configure(text="STOPPED")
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
