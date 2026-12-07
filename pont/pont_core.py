"""Pont MIDI -> port serie pour l'interrupteur, sans interface graphique.

Differences avec Hairless :
  - cree sa propre sortie MIDI « Thunder Link » (pilote teVirtualMIDI,
    installe avec loopMIDI) : plus besoin de loopMIDI, et ce port n'est lisible
    par aucun logiciel, donc aucune boucle (« feedback detected ») possible ;
  - DTR et RTS ne sont jamais actives : ouvrir ou fermer le port ne redemarre
    pas la carte (RTS la remet a zero, mesure du 2026-12-02) ;
  - coupe toutes les notes avant de fermer ;
  - lit l'etat de la carte toutes les 2 s (armement, lancement, notes) ;
  - se reconnecte seul si le cable ou le port MIDI disparait.
"""
import ctypes
import queue
import re
import threading
import time

import rtmidi
import serial
import serial.tools.list_ports

BAUD = 115200
STATE_REQUEST = bytes([0xF0, 0x7D, 0x01, 0xF7])
ALL_OFF = b"".join(bytes([0xB0 | c, 64, 0, 0xB0 | c, 123, 0, 0xB0 | c, 120, 0]) for c in range(16))
SILICON_LABS = (0x10C4, 0xEA60)
VIRTUAL_NAME = "Thunder Link"
VIRTUAL_LABEL = VIRTUAL_NAME + " (created by the bridge)"
TE_PARSE_RX, TE_RX_ONLY = 1, 4
MIDI_CLOCK = 0xF8


def midi_inputs():
    m = rtmidi.MidiIn()
    try:
        return m.get_ports()
    finally:
        m.delete()


def midi_outputs():
    m = rtmidi.MidiOut()
    try:
        return m.get_ports()
    finally:
        m.delete()


def serial_ports():
    """[(port, description)], la carte (CP210x) en premier."""
    ports = sorted(serial.tools.list_ports.comports(), key=lambda p: (p.vid, p.pid) != SILICON_LABS)
    return [(p.device, p.description) for p in ports]


def base_name(name):
    """rtmidi ajoute un numero ("loopMIDI Port 1") qui change d'une fois a l'autre."""
    return re.sub(r"\s+\d+$", "", name)


def find_midi(inputs, wanted):
    for i, name in enumerate(inputs):
        if name == wanted:
            return i
    for i, name in enumerate(inputs):
        if base_name(name) == base_name(wanted):
            return i
    return -1


def sources():
    """Choix proposes : la sortie creee par le pont d'abord, puis les entrees MIDI."""
    return [VIRTUAL_LABEL] + midi_inputs()


def default_midi(inputs, wanted=""):
    if wanted and find_midi(inputs, wanted) >= 0:
        return inputs[find_midi(inputs, wanted)]
    if VIRTUAL_LABEL in inputs:
        return VIRTUAL_LABEL
    for name in inputs:
        if "loopmidi" in name.lower():
            return name
    return inputs[0] if inputs else ""


def parse_state(line):
    """Ligne 'V2 cle=valeur ...' de la carte -> dict."""
    return {k: v for k, v in re.findall(r"(\w+)=([^\s]+)", line)}


def open_serial(port, url=False):
    """Ouvre sans jamais activer DTR ni RTS, ni a l'ouverture ni ensuite."""
    if url:
        s = serial.serial_for_url(port, baudrate=BAUD, timeout=0.05, write_timeout=0.5, do_not_open=True)
    else:
        s = serial.Serial()
        s.port = port
        s.baudrate = BAUD
        s.timeout = 0.05
        s.write_timeout = 0.5
    s.dtr = False
    s.rts = False
    s.open()
    return s


class VirtualPort:
    """Sortie MIDI creee par le pont. Les logiciels y ecrivent ; personne ne la lit."""

    def __init__(self, name, on_data):
        dll = "teVirtualMIDI64.dll" if ctypes.sizeof(ctypes.c_void_p) == 8 else "teVirtualMIDI.dll"
        try:
            te = ctypes.WinDLL(dll, use_last_error=True)
        except OSError:
            raise OSError("teVirtualMIDI driver missing: install loopMIDI (only its driver is used)")
        te.virtualMIDICreatePortEx2.restype = ctypes.c_void_p
        te.virtualMIDICreatePortEx2.argtypes = [ctypes.c_wchar_p, ctypes.c_void_p, ctypes.c_void_p, ctypes.c_uint32, ctypes.c_uint32]
        te.virtualMIDIGetData.restype = ctypes.c_int
        te.virtualMIDIGetData.argtypes = [ctypes.c_void_p, ctypes.c_void_p, ctypes.POINTER(ctypes.c_uint32)]
        te.virtualMIDIShutdown.argtypes = [ctypes.c_void_p]
        te.virtualMIDIClosePort.argtypes = [ctypes.c_void_p]
        h, err = None, 0
        # Ecriture seule si le pilote le permet ; sinon port classique (le pont ne lui renvoie rien).
        for flags in (TE_PARSE_RX | TE_RX_ONLY, TE_PARSE_RX):
            h = te.virtualMIDICreatePortEx2(name, None, None, 65535, flags)
            if h:
                break
            err = ctypes.get_last_error()
            if err in (183, 1379):  # nom deja utilise
                raise OSError("the name \"%s\" is already taken (loopMIDI port with the same name? delete it)" % name)
        if not h:
            raise OSError("cannot create the MIDI port (Windows error %d)" % err)
        self.te, self.h, self.name, self.on_data = te, h, name, on_data
        self.t = threading.Thread(target=self._run, args=(h,), daemon=True)
        self.t.start()

    def _run(self, h):
        buf = ctypes.create_string_buffer(65536)
        while True:
            n = ctypes.c_uint32(len(buf))
            if not self.te.virtualMIDIGetData(h, buf, ctypes.byref(n)):
                return  # fermeture ou erreur du pilote : le superviseur recree le port
            msg = buf.raw[:n.value]
            if msg and msg[0] != MIDI_CLOCK:
                self.on_data(msg)

    def alive(self):
        return self.h is not None and self.t.is_alive()

    def close(self):
        h, self.h = self.h, None
        if h:
            self.te.virtualMIDIShutdown(h)
            self.t.join(timeout=1)
            self.te.virtualMIDIClosePort(h)


class RtInput:
    """Entree MIDI existante (clavier, loopMIDI...)."""

    def __init__(self, name, on_data):
        names = midi_inputs()
        i = find_midi(names, name)
        if i < 0:
            raise OSError("MIDI input missing: " + name)
        self.name = name
        self.m = rtmidi.MidiIn()
        # Sysex et Active Sensing transmis (la carte s'en sert) ; horloge ignoree.
        self.m.ignore_types(sysex=False, timing=True, active_sense=False)
        self.m.set_callback(lambda event, _d=None: event[0] and on_data(bytes(event[0])))
        self.m.open_port(i)

    def alive(self):
        return find_midi(midi_inputs(), self.name) >= 0

    def close(self):
        try:
            self.m.cancel_callback()
            self.m.close_port()
            self.m.delete()
        except Exception:
            pass


class Bridge:
    """Transmet une source MIDI vers un port serie. Threads internes."""

    def __init__(self, midi_name, port, url=False, on_event=None, virtual_name=VIRTUAL_NAME):
        self.midi_name, self.port, self.url, self.virtual_name = midi_name, port, url, virtual_name
        self.on_event = on_event or (lambda kind, text: None)
        self.messages = 0
        self.bytes = 0
        self.state = {}
        self.state_time = 0.0
        self.status = "STOPPED"
        self._q = queue.Queue(maxsize=4096)
        self._stop = threading.Event()
        self._serial = None
        self._midi = None
        self._threads = []
        self.dropped = 0

    @property
    def virtual(self):
        return self.midi_name == VIRTUAL_LABEL

    # --- MIDI -> file
    def _on_midi(self, msg):
        try:
            self._q.put_nowait(msg)
        except queue.Full:
            self.dropped += 1

    def _open_midi(self):
        if self.virtual:
            return VirtualPort(self.virtual_name, self._on_midi)
        return RtInput(self.midi_name, self._on_midi)

    def _close_midi(self):
        m, self._midi = self._midi, None
        if m:
            m.close()

    def _close_serial(self, notes_off=True):
        s, self._serial = self._serial, None
        if s:
            try:
                if notes_off:
                    s.write(ALL_OFF)
                    s.flush()
            except Exception:
                pass
            try:
                s.close()
            except Exception:
                pass

    # --- boucles
    def _writer(self):
        last_request = 0.0
        while not self._stop.is_set():
            s = self._serial
            if not s:
                time.sleep(0.05)
                continue
            try:
                msg = self._q.get(timeout=0.05)
            except queue.Empty:
                msg = None
            try:
                if msg:
                    s.write(msg)
                    self.messages += 1
                    self.bytes += len(msg)
                if time.time() - last_request > 2:
                    last_request = time.time()
                    s.write(STATE_REQUEST)
            except Exception as e:
                self._lost("serial port lost: %s" % e)

    def _reader(self):
        buf = b""
        while not self._stop.is_set():
            s = self._serial
            if not s:
                time.sleep(0.05)
                continue
            try:
                buf += s.read(256)
            except Exception as e:
                self._lost("serial port lost: %s" % e)
                continue
            while b"\n" in buf:
                line, buf = buf.split(b"\n", 1)
                text = line.decode("latin-1").strip()
                i = text.find("V2 ")
                if i >= 0:
                    self.state = parse_state(text[i:])
                    self.state_time = time.time()
            buf = buf[-512:]

    def _lost(self, why):
        if self._serial:
            self._close_serial(notes_off=False)
            self.status = "RECONNECTING"
            self.on_event("erreur", why)

    def _supervisor(self):
        while not self._stop.is_set():
            try:
                if self._midi and not self._midi.alive():
                    self._close_midi()
                    raise OSError("MIDI source gone")
                if not self._midi:
                    self._midi = self._open_midi()
                    self.on_event("info", ("MIDI output created: \"%s\"" % self.virtual_name) if self.virtual
                                  else "MIDI input opened: " + self.midi_name)
                if not self._serial:
                    self._serial = open_serial(self.port, self.url)
                    self.status = "CONNECTED"
                    self.on_event("info", "port open: %s (DTR and RTS inactive)" % self.port)
            except Exception as e:
                self.status = "RECONNECTING"
                self.on_event("erreur", str(e))
            self._stop.wait(2)

    def start(self):
        self._stop.clear()
        self.status = "STARTING"
        for f in (self._supervisor, self._writer, self._reader):
            t = threading.Thread(target=f, daemon=True)
            t.start()
            self._threads.append(t)

    def stop(self):
        self._stop.set()
        for t in self._threads:
            t.join(timeout=2)
        self._threads.clear()
        self._close_midi()
        self._close_serial(notes_off=True)
        self.status = "STOPPED"

    def all_notes_off(self):
        """Envoye avant toute note en attente."""
        s = self._serial
        if s:
            try:
                with self._q.mutex:
                    self._q.queue.clear()
                s.write(ALL_OFF)
            except Exception as e:
                self._lost(str(e))
