"""Etape 0 : l'ecran peut-il etre dessine entierement a distance ?

Le firmware v1 relie l'USB a l'ecran (sysex 0x0205), tout se passe ensuite depuis
le PC. Aucune ecriture permanente : l'ecran est remis a zero a la fin (rest).

    pip install pyserial
    python nextion_bench.py COM4 [921600] [--touch secondes]
"""
import statistics
import sys
import time
import serial

PORT = sys.argv[1] if len(sys.argv) > 1 else "COM4"
BAUD = int(sys.argv[2]) if len(sys.argv) > 2 and sys.argv[2].isdigit() else 115200
TOUCH = float(sys.argv[sys.argv.index("--touch") + 1]) if "--touch" in sys.argv else 0
END = b"\xff\xff\xff"


def rgb(h):
    r, g, b = (int(h[i:i + 2], 16) for i in (1, 3, 5))
    return (r >> 3) << 11 | (g >> 2) << 5 | b >> 3


BG, SURF, SURF2, BORDER = map(rgb, ("#111318", "#1B1E25", "#242832", "#2C313C"))
TEXT, MUTED, ACCENT, DANGER, OK = map(rgb, ("#E7E9EE", "#8B91A1", "#8B7DFF", "#E5484D", "#3DD68C"))

s = serial.Serial()
s.port, s.baudrate, s.timeout = PORT, 115200, 0.02
s.dtr = s.rts = False
s.open()


def read_msg(timeout=1.0):
    """Une reponse de l'ecran (sans les 3 octets de fin) ou None."""
    buf = read_msg.buf
    t = time.perf_counter()
    while True:
        i = buf.find(END)
        if i >= 0:
            msg = bytes(buf[:i])
            del buf[:i + 3]
            return msg
        if time.perf_counter() - t > timeout:
            return None
        buf += s.read(max(1, s.in_waiting))


read_msg.buf = bytearray()
errors = []


def send(*cmds):
    s.write(b"".join(c.encode("latin-1") + END for c in cmds))


def fence(timeout=3.0):
    """Attend que l'ecran ait execute tout ce qui precede."""
    send("get dim")
    while True:
        m = read_msg(timeout)
        if m is None:
            errors.append("pas de reponse")
            return False
        if m[:1] == b"\x71":
            return True
        if len(m) == 1 and m[0] != 1:
            errors.append("code 0x%02x" % m[0])
        elif m[:1] in (b"\x67", b"\x68"):
            touches.append(m)


touches = []


def batch(cmds, limit=700):
    """Envoie par paquets plus petits que le tampon de l'ecran."""
    chunk, size = [], 0
    for c in cmds:
        if size + len(c) + 3 > limit:
            send(*chunk)
            fence()
            chunk, size = [], 0
        chunk.append(c)
        size += len(c) + 3
    if chunk:
        send(*chunk)
    return fence()


def fill(x, y, w, h, c):
    return "fill %d,%d,%d,%d,%d" % (x, y, w, h, c)


def txt(x, y, w, h, font, col, bg, t, center=1):
    return 'xstr %d,%d,%d,%d,%d,%d,%d,%d,1,1,"%s"' % (x, y, w, h, font, col, bg, center, t)


def card(i, armed):
    x, y = 8 + (i % 3) * 218, 62 + (i // 3) * 150
    bg = SURF2 if armed else SURF
    return [fill(x, y, 210, 142, ACCENT if armed else BORDER), fill(x + 2, y + 2, 206, 138, bg),
            txt(x + 10, y + 8, 190, 28, 0, TEXT, bg, "Bobine %d" % (i + 1), 0),
            txt(x + 10, y + 38, 190, 26, 0, MUTED, bg, "Profil demo", 0),
            txt(x + 10, y + 100, 90, 30, 0, OK if armed else MUTED, bg, "ARME" if armed else "libre", 0),
            fill(x + 110, y + 110, 88, 10, BORDER)]


def page():
    c = ["fill 0,0,800,480,%d" % BG, txt(12, 8, 300, 44, 1, TEXT, BG, "Show", 0)]
    for i in range(6):
        c += card(i, i == 1)
    c += [fill(664, 8, 128, 464, DANGER), txt(664, 200, 128, 60, 1, TEXT, DANGER, "STOP")]
    for k, n in enumerate(("Transient", "MIDI", "Lecteur")):
        c += [fill(8 + k * 218, 380, 210, 44, SURF2), txt(8 + k * 218, 380, 210, 44, 0, TEXT, SURF2, n)]
    return c


def timed(name, fn, n=20, goal=None):
    t = []
    for k in range(n):
        a = time.perf_counter()
        fn(k)
        t.append((time.perf_counter() - a) * 1e3)
    t.sort()
    print("%-34s median %6.1f ms   max %6.1f ms%s" % (
        name, statistics.median(t), t[-1], "" if goal is None else "   (objectif < %d)" % goal))
    return statistics.median(t)


# --- demarrage du firmware v1, puis liaison USB-ecran
s.rts = True
time.sleep(0.1)
s.rts = False
time.sleep(9)
s.reset_input_buffer()
s.write(bytes([0xF0, 0, 0x26, 5, 1, 0x7F, 5, 2, 4, 1, 0, 0, 0, 0, 0, 0xF7]))
time.sleep(0.5)
s.reset_input_buffer()
try:
    send("")
    time.sleep(0.1)
    s.reset_input_buffer()
    send("bkcmd=3", "tsw 255,0", "vis 255,0", "sleep=0")
    if not fence():
        sys.exit("L'ecran ne repond pas par la liaison USB")
    if BAUD != 115200:
        send("baud=%d" % BAUD)
        s.flush()
        time.sleep(0.2)
        s.baudrate = BAUD
        time.sleep(0.1)
        s.reset_input_buffer()
        read_msg.buf.clear()
        if not fence():
            sys.exit("Pas de reponse a %d bauds" % BAUD)
    errors.clear()
    send("bkcmd=2")  # erreurs seulement
    fence()
    print("Vitesse :", BAUD)
    timed("aller-retour seul", lambda k: fence(), 50)
    timed("page Show complete", lambda k: batch(page()), 10)
    timed("une carte (armement)", lambda k: batch(card(0, k % 2)), 30, 50)
    timed("valeur numerique", lambda k: batch([txt(100, 12, 140, 40, 1, TEXT, BG, str(100 + k))]), 50, 50)
    timed("6 vumetres", lambda k: batch([fill(118 + (i % 3) * 218, 172 + (i // 3) * 150, (k * 7 + i * 11) % 88 + 1, 10, ACCENT) for i in range(6)]), 50, 50)

    def drag(k):
        send("get tch0", "get tch1")
        got = 0
        while got < 2:
            m = read_msg()
            if m is None:
                errors.append("tch")
                return
            got += m[:1] == b"\x71"
        x = 20 + (k * 9) % 600
        batch([fill(20, 440, 620, 24, SURF2), fill(20, 440, x, 24, ACCENT), txt(300, 12, 160, 40, 1, TEXT, BG, "%d us" % x)])
    m = timed("image de curseur (tactile+dessin)", drag, 80, 66)
    print("   -> %.0f images/s (objectif >= 15)" % (1000 / m))
    print("erreurs :", errors[:8] or "aucune", len(errors))

    if TOUCH:
        batch(page())
        send("sendxy=1")
        fence()
        print("Touchez l'ecran pendant %d s" % TOUCH, flush=True)
        t = time.perf_counter()
        n = 0
        while time.perf_counter() - t < TOUCH:
            m = read_msg(0.05)
            if m and m[:1] == b"\x67" and len(m) >= 6:
                x, y, down = m[1] << 8 | m[2], m[3] << 8 | m[4], m[5]
                n += 1
                a = time.perf_counter()
                batch([fill(max(0, x - 6), max(0, y - 6), 12, 12, OK if down else DANGER)])
                print("touche %3d,%3d %s  trace en %.1f ms" % (x, y, "appui" if down else "relache", (time.perf_counter() - a) * 1e3), flush=True)
        print("evenements tactiles :", n)
finally:
    send("sendxy=0", "rest")
    s.flush()
    time.sleep(0.3)
    s.rts = True  # retour au firmware v1 normal
    time.sleep(0.1)
    s.rts = False
    s.close()
