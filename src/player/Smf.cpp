#include "Smf.h"
#include <string.h>

static uint32_t be(const uint8_t* p, int n)
{
    uint32_t v = 0;
    for (int i = 0; i < n; i++) v = (v << 8) | p[i];
    return v;
}

bool Smf::open(SmfSource* s)
{
    src = s;
    trackCount = 0;
    baseTick = 0;
    baseUS = 0;
    smpte = false;
    err = NONE;
    uint8_t h[14];
    if (!s || s->read(0, h, 14) != 14)
    {
        err = READ;
        return false;
    }
    uint32_t hlen = be(h + 4, 4);
    if (memcmp(h, "MThd", 4) || hlen < 6 || hlen > 1000)
    {
        err = NOT_MIDI;
        return false;
    }
    fmt = be(h + 8, 2);
    uint32_t division = be(h + 12, 2);
    if (fmt > 1 || division == 0)
    {
        err = FORMAT;
        return false;
    }
    if (division & 0x8000)
    {
        // SMPTE : images par seconde x unites par image, tempo ignore.
        int fps = -(int8_t) (division >> 8);
        uint32_t tpf = division & 0xff;
        if (tpf == 0 || (fps != 24 && fps != 25 && fps != 29 && fps != 30))
        {
            err = FORMAT;
            return false;
        }
        smpte = true;
        num = fps == 29 ? 100000000ULL : 1000000ULL;
        den = (fps == 29 ? 2997ULL : (uint64_t) fps) * tpf;
    }
    else
    {
        num = 500000; // 120 noires/min par defaut
        den = division;
    }

    // Morceaux : MTrk gardes, autres sautes. Fin bornee par la taille du fichier.
    uint32_t size = s->size(), pos = 8 + hlen;
    while (pos + 8 <= size && trackCount < MAX_TRACKS)
    {
        uint8_t c[8];
        if (s->read(pos, c, 8) != 8)
        {
            break;
        }
        uint32_t len = be(c + 4, 4), start = pos + 8;
        uint32_t end = len > size - start ? size : start + len;
        if (!memcmp(c, "MTrk", 4))
        {
            Track& t = track[trackCount++];
            t = Track();
            t.pos = start;
            t.end = end;
            t.done = false;
            uint32_t d;
            if (!varlen(t, d))
            {
                t.done = true;
            }
            t.tick = d;
        }
        if (end <= pos)
        {
            break;
        }
        pos = end;
    }
    if (!trackCount)
    {
        err = NO_TRACK;
        return false;
    }
    return true;
}

bool Smf::byte(Track& t, uint8_t& b)
{
    if (t.pos >= t.end)
    {
        return false;
    }
    if (t.pos < t.cacheAt || t.pos >= t.cacheAt + t.cacheLen)
    {
        uint32_t n = t.end - t.pos;
        if (n > sizeof(t.cache)) n = sizeof(t.cache);
        int r = src->read(t.pos, t.cache, n);
        if (r <= 0)
        {
            err = READ;
            return false;
        }
        t.cacheAt = t.pos;
        t.cacheLen = (uint32_t) r;
    }
    b = t.cache[t.pos++ - t.cacheAt];
    return true;
}

bool Smf::varlen(Track& t, uint32_t& v)
{
    v = 0;
    for (int i = 0; i < 4; i++)
    {
        uint8_t b;
        if (!byte(t, b))
        {
            return false;
        }
        v = (v << 7) | (b & 0x7f);
        if (!(b & 0x80))
        {
            return true;
        }
    }
    return false; // plus de 4 octets : abime
}

int64_t Smf::timeAt(uint64_t tick) const
{
    uint64_t d = tick - baseTick;
    // Borne : evite tout debordement (au-dela de MAX_US, c'est la fin).
    if (d > (uint64_t) MAX_US / (num / den + 1))
    {
        return MAX_US + 1;
    }
    return baseUS + (int64_t) (d * num / den);
}

bool Smf::next(Event& e)
{
    while (true)
    {
        // Piste dont l'evenement est le plus tot ; a egalite, la premiere.
        Track* t = nullptr;
        for (uint32_t i = 0; i < trackCount; i++)
        {
            if (!track[i].done && (!t || track[i].tick < t->tick))
            {
                t = &track[i];
            }
        }
        if (!t)
        {
            return false;
        }
        int64_t us = timeAt(t->tick);
        if (us > MAX_US)
        {
            return false;
        }

        uint8_t b;
        if (!byte(*t, b))
        {
            finish(*t);
            continue;
        }
        uint8_t status = b, first = 0;
        bool haveFirst = false;
        if (b < 0x80)
        {
            if (!t->running)
            {
                finish(*t); // donnee sans statut : piste abimee
                continue;
            }
            status = t->running;
            first = b;
            haveFirst = true;
        }

        bool emit = false, ok = true;
        if (status == 0xff)
        {
            uint8_t type;
            uint32_t len;
            ok = byte(*t, type) && varlen(*t, len) && len <= t->end - t->pos;
            if (ok && type == 0x2f)
            {
                finish(*t);
                continue;
            }
            if (ok && type == 0x03 && !t->name[0] && len)
            {
                // Nom de piste : ASCII imprimable seulement, 16 caracteres au plus.
                uint32_t keep = len < 16 ? len : 16, k = 0;
                for (uint32_t q = 0; ok && q < keep; q++)
                {
                    uint8_t c;
                    ok = byte(*t, c);
                    if (ok && c >= 32 && c < 127 && c != '"' && c != '\\') t->name[k++] = (char) c;
                }
                t->name[k] = 0;
                t->pos += len - keep;
            }
            else if (ok && type == 0x51 && len == 3 && !smpte)
            {
                uint8_t q[3];
                ok = byte(*t, q[0]) && byte(*t, q[1]) && byte(*t, q[2]);
                uint32_t tempo = be(q, 3);
                if (ok && tempo)
                {
                    baseUS = us;
                    baseTick = t->tick;
                    num = tempo;
                }
            }
            else if (ok)
            {
                t->pos += len;
            }
        }
        else if (status == 0xf0 || status == 0xf7)
        {
            uint32_t len;
            ok = varlen(*t, len) && len <= t->end - t->pos;
            if (ok)
            {
                t->pos += len;
            }
            t->running = 0;
        }
        else if (status >= 0xf1)
        {
            ok = false; // pas de message systeme dans un fichier
        }
        else
        {
            uint8_t kind = status & 0xf0;
            int n = (kind == 0xc0 || kind == 0xd0) ? 1 : 2;
            e.b[0] = status;
            e.len  = (uint8_t) (1 + n);
            if (haveFirst)
            {
                e.b[1] = first;
            }
            else
            {
                ok = byte(*t, e.b[1]);
            }
            if (ok && n == 2)
            {
                ok = byte(*t, e.b[2]);
            }
            else
            {
                e.b[2] = 0;
            }
            ok = ok && e.b[1] < 0x80 && e.b[2] < 0x80;
            t->running = status;
            emit = ok;
        }

        // Delai jusqu'a l'evenement suivant de cette piste.
        uint32_t d = 0;
        if (!ok || !varlen(*t, d))
        {
            finish(*t);
        }
        else
        {
            t->tick += d;
        }
        if (emit)
        {
            e.us = us;
            e.track = (uint8_t) (t - track);
            return true;
        }
    }
}

void Smf::channelNotes(uint32_t notes[16]) const
{
    static Smf copy;
    for (int c = 0; c < 16; c++) notes[c] = 0;
    if (!copy.open(src))
    {
        return;
    }
    Event e;
    for (uint32_t k = 0; k < 2000000 && copy.next(e); k++)
    {
        if ((e.b[0] & 0xf0) == 0x90 && e.b[2]) notes[e.b[0] & 15]++;
    }
}

uint32_t Smf::trackInfo(TrackInfo* out, uint32_t max) const
{
    static Smf copy;
    if (!copy.open(src))
    {
        return 0;
    }
    uint32_t n = copy.trackCount < max ? copy.trackCount : max;
    for (uint32_t i = 0; i < n; i++) out[i] = TrackInfo();
    Event e;
    for (uint32_t k = 0; k < 2000000 && copy.next(e); k++)
    {
        if (e.track < n && (e.b[0] & 0xf0) == 0x90 && e.b[2])
        {
            out[e.track].notes++;
            out[e.track].chans |= 1u << (e.b[0] & 15);
        }
    }
    for (uint32_t i = 0; i < n; i++)
    {
        memcpy(out[i].name, copy.track[i].name, sizeof(out[i].name));
    }
    return n;
}

bool TrackScan::start(SmfSource* s, Smf::TrackInfo* o, uint32_t max)
{
    out = o;
    n = 0;
    seen = 0;
    finished = true;
    if (!smf.open(s))
    {
        return false;
    }
    n = smf.tracks() < max ? smf.tracks() : max;
    for (uint32_t i = 0; i < n; i++) out[i] = Smf::TrackInfo();
    finished = false;
    return true;
}

bool TrackScan::step(uint32_t budget)
{
    Smf::Event e;
    for (uint32_t k = 0; k < budget && !finished; k++)
    {
        if (seen++ >= 2000000 || !smf.next(e))
        {
            for (uint32_t i = 0; i < n; i++)
            {
                memcpy(out[i].name, smf.trackName(i), sizeof(out[i].name));
                out[i].name[sizeof(out[i].name) - 1] = 0;
            }
            finished = true;
            break;
        }
        if (e.track < n && (e.b[0] & 0xf0) == 0x90 && e.b[2])
        {
            out[e.track].notes++;
            out[e.track].chans |= 1u << (e.b[0] & 15);
        }
    }
    return finished;
}

int64_t Smf::duration(uint8_t* lo, uint8_t* hi) const
{
    static Smf copy; // ~3 Ko : hors pile ; appele par une seule tache
    uint8_t a = 127, b = 0;
    if (lo) *lo = 0;
    if (hi) *hi = 0;
    if (!copy.open(src)) // depuis le debut, quelle que soit la position
    {
        return 0;
    }
    Event e;
    int64_t last = 0;
    for (uint32_t k = 0; k < 2000000 && copy.next(e); k++)
    {
        last = e.us;
        if ((e.b[0] & 0xf0) == 0x90 && e.b[2] && (e.b[0] & 15) != 9)
        {
            if (e.b[1] < a) a = e.b[1];
            if (e.b[1] > b) b = e.b[1];
        }
    }
    if (b >= a)
    {
        if (lo) *lo = a;
        if (hi) *hi = b;
    }
    return last;
}
