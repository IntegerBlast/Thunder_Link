"""Essais du pont sans la carte : un logiciel ecrit dans la sortie MIDI creee par
le pont -> pont -> faux port serie (loop://). La sortie d'essai porte un autre nom
que la vraie ; rien n'atteint la carte."""
import subprocess
import sys
import time

import rtmidi

import pont_core as core

TEST = "Essai pont interrupteur"
fails = 0


def check(ok, what):
    global fails
    if not ok:
        fails += 1
        print("  ECHEC :", what)


def outputs_seen_by_others():
    """Windows fige la liste des peripheriques MIDI par processus : on demande a un autre."""
    r = subprocess.run([sys.executable, "-c", "import rtmidi; print(repr(rtmidi.MidiOut().get_ports()))"], capture_output=True, text=True)
    return eval(r.stdout)


def wait(cond, t=6):
    t0 = time.time()
    while not cond() and time.time() - t0 < t:
        time.sleep(0.05)
    return cond()


print("Etat de la carte, choix des sources")
st = core.parse_state("xx V2 prof=4 estop=DESACTIVE t=4 arme=5 marche=1 voix=3 usb=12")
check(st == {"prof": "4", "estop": "DESACTIVE", "t": "4", "arme": "5", "marche": "1", "voix": "3", "usb": "12"}, st)
check(core.default_midi([core.VIRTUAL_LABEL, "loopMIDI Port 0"]) == core.VIRTUAL_LABEL, "port du pont par defaut")
check(core.default_midi(["Microsoft GS", "loopMIDI Port 0"]) == "loopMIDI Port 0", "loopMIDI sinon")
check(core.default_midi(["A", "B 2"], "B 1") == "B 2", "choix memorise malgre le numero")
check(core.find_midi(["X 3", "loopMIDI Port 2"], "loopMIDI Port 0") == 1, "numero change")
check(len(core.ALL_OFF) == 16 * 9 and core.ALL_OFF[:3] == bytes([0xB0, 64, 0]), "coupure")

print("Port serie : DTR et RTS jamais actifs")
real = core.serial.Serial


class Probe(real):
    seen = []

    def _update_dtr_state(self):
        Probe.seen.append(("dtr", self._dtr_state))

    def _update_rts_state(self):
        Probe.seen.append(("rts", self._rts_state))

    def open(self):
        Probe.seen.append(("open", self._dtr_state, self._rts_state))
        self.is_open = True

    def close(self):
        self.is_open = False


core.serial.Serial = Probe
s = core.open_serial("COMX")
check(Probe.seen and Probe.seen[0][0] == "open" and Probe.seen[0][1:] == (False, False), Probe.seen)
check(all(not e[-1] for e in Probe.seen), Probe.seen)
s.close()
core.serial.Serial = real

print("Sortie MIDI creee par le pont")
events = []
b = core.Bridge(core.VIRTUAL_LABEL, "loop://", url=True, on_event=lambda k, t: events.append((k, t)), virtual_name=TEST)
b.start()
check(wait(lambda: b.status == "CONNECTED"), "connexion : %s %s" % (b.status, events))
outs = core.midi_outputs()
k = core.find_midi(outs, TEST)
check(k >= 0, "sortie invisible pour les logiciels : %s" % outs)
check(core.find_midi(core.midi_inputs(), TEST) < 0, "le port est lisible : boucle possible")
try:
    core.VirtualPort(TEST, lambda m: None).close()
    check(False, "deux ports du meme nom")
except OSError as e:
    check("already taken" in str(e), e)

print("Bout a bout : logiciel -> sortie du pont -> faux port serie")
out = rtmidi.MidiOut()
out.open_port(k)
sent = []
for i in range(300):
    m = [0x90 | (i % 16), 30 + i % 60, 1 + i % 120] if i % 3 else [0xB0 | (i % 16), 7, i % 128]
    sent.append(m)
    out.send_message(m)
    if i % 50 == 0:
        time.sleep(0.01)
sx = [0xF0, 0x00, 0x26, 0x05, 0x01, 0x7F, 0x03, 0x00, 0x00, 0x00, 0x04, 0x02, 0, 0, 0, 0xF7]
out.send_message(sx)
out.send_message([0xF8])  # horloge : ignoree
out.send_message([0xFE])  # active sensing : transmis
wait(lambda: b.messages >= 302, 3)
time.sleep(0.3)
check(b.messages == 302, "messages %d" % b.messages)
check(b.bytes == sum(map(len, sent)) + len(sx) + 1, "octets %d" % b.bytes)
check(b.dropped == 0, "perdus %d" % b.dropped)
out.close_port()
out.delete()

print("Reponse de la carte lue")
b._serial.write(b"garbage\r\nV2 prof=4 arme=1 marche=1 voix=2 usb=9\r\n")
time.sleep(0.5)
check(b.state.get("voix") == "2" and b.state.get("arme") == "1", b.state)

print("Port serie perdu puis retrouve ; port MIDI perdu puis recree")
b._lost("essai")
check(wait(lambda: b.status == "CONNECTED"), "reconnexion serie")
b._midi.te.virtualMIDIShutdown(b._midi.h)  # le pilote coupe le port
check(wait(lambda: b._midi is not None and b._midi.alive() and core.find_midi(outputs_seen_by_others(), TEST) >= 0, 8), "port recree")

print("Arret : notes coupees, port retire")
written = []
orig = b._serial.write
b._serial.write = lambda d: (written.append(bytes(d)), orig(d))[1]
b.stop()
check(any(core.ALL_OFF in w for w in written), "pas de coupure a l'arret")
check(wait(lambda: core.find_midi(outputs_seen_by_others(), TEST) < 0, 4), "port encore present")
print("\n%d ECHEC(S)" % fails if fails else "\nTOUT EST BON")
sys.exit(1 if fails else 0)
