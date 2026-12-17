#include "PlayerCore.h"

void PlayerCore::flush()
{
    // Le consommateur sautera tout ce qui precede et coupera les notes.
    flushTo.store(head.load(std::memory_order_relaxed), std::memory_order_release);
}

bool PlayerCore::start(SmfSource* s, int64_t nowUS)
{
    flush();
    pending = fileDone = false;
    savedCount = savedNext = 0;
    source = s;
    if (!smf.open(s))
    {
        st = FAILED;
        lengthUS = 0;
        lo = hi = 0;
        return false;
    }
    lengthUS = smf.duration(&lo, &hi);
    startUS = nowUS + 50000; // laisse le temps de remplir la file
    st = PLAYING;
    return true;
}

void PlayerCore::pause(int64_t nowUS)
{
    if (st != PLAYING)
    {
        return;
    }
    st = PAUSED;
    pausedAtUS = nowUS;
    flush();
    // Deposes mais pas encore dus : rejoues a la reprise, dans l'ordre, avant le reste.
    uint32_t t = tail.load(std::memory_order_acquire), h = head.load(std::memory_order_relaxed);
    savedCount = savedNext = 0;
    for (; t != h; t++)
    {
        Item it = q[t % QUEUE];
        if (it.us > nowUS)
        {
            it.us -= startUS;
            saved[savedCount++] = it;
        }
    }
}

void PlayerCore::resume(int64_t nowUS)
{
    if (st == PAUSED)
    {
        startUS += nowUS - pausedAtUS;
        st = PLAYING;
    }
}

bool PlayerCore::seek(int64_t targetUS, int64_t nowUS, void (*idle)())
{
    if ((st != PLAYING && st != PAUSED) || !source)
    {
        return false;
    }
    if (targetUS < 0) targetUS = 0;
    if (targetUS > lengthUS) targetUS = lengthUS;
    flush();
    pending = fileDone = false;
    savedCount = savedNext = 0;
    if (!smf.open(source))
    {
        st = FAILED;
        return false;
    }
    // Etat des canaux a la date visee (apres aiguillage des pistes).
    static constexpr uint8_t CCS[] = {0, 1, 7, 10, 11, 32, 91, 93}; // banque, modulation, volume, pan, expression, effets
    int16_t prog[16], bend[16][2], cc[16][sizeof(CCS)];
    for (int c = 0; c < 16; c++)
    {
        prog[c] = bend[c][0] = -1;
        for (uint32_t k = 0; k < sizeof(CCS); k++) cc[c][k] = -1;
    }
    uint32_t n = 0;
    while (true)
    {
        if (!smf.next(next))
        {
            fileDone = true;
            break;
        }
        if (next.us >= targetUS)
        {
            pending = true; // premier message a jouer
            break;
        }
        if (idle && ++n % 512 == 0) idle();
        uint8_t m = next.track < MAP_TRACKS ? trackMap[next.track] : 0;
        uint8_t ch = m >= 1 && m <= 16 ? (uint8_t) (m - 1) : (uint8_t) (next.b[0] & 0x0f);
        switch (next.b[0] & 0xf0)
        {
            case 0xc0: prog[ch] = next.b[1]; break;
            case 0xe0: bend[ch][0] = next.b[1]; bend[ch][1] = next.b[2]; break;
            case 0xb0:
                for (uint32_t k = 0; k < sizeof(CCS); k++)
                    if (next.b[1] == CCS[k]) cc[ch][k] = next.b[2];
                break;
            default: break; // notes passees : ignorees
        }
    }
    if (smf.error() == Smf::READ)
    {
        st = FAILED;
        return false;
    }
    // Rejoues juste avant la suite, par la meme file que la reprise apres pause.
    auto put = [&](uint8_t a, uint8_t b, uint8_t c, uint8_t len) {
        if (savedCount < QUEUE) saved[savedCount++] = Item{targetUS, {a, b, c}, len};
    };
    for (uint8_t c = 0; c < 16; c++)
    {
        for (uint32_t k = 0; k < sizeof(CCS); k++)
            if (cc[c][k] >= 0) put((uint8_t) (0xb0 | c), CCS[k], (uint8_t) cc[c][k], 3);
        if (prog[c] >= 0) put((uint8_t) (0xc0 | c), (uint8_t) prog[c], 0, 2);
        if (bend[c][0] >= 0) put((uint8_t) (0xe0 | c), (uint8_t) bend[c][0], (uint8_t) bend[c][1], 3);
    }
    if (st == PAUSED)
    {
        pausedAtUS = nowUS;
        startUS = nowUS - targetUS;
    }
    else
    {
        startUS = nowUS + 50000 - targetUS; // laisse le temps de remplir la file
    }
    return true;
}

void PlayerCore::stop()
{
    if (st != IDLE)
    {
        flush();
    }
    st = IDLE;
    pending = false;
    savedCount = savedNext = 0;
}

int64_t PlayerCore::positionUS(int64_t nowUS) const
{
    if (st == IDLE || st == FAILED) return 0;
    if (st == ENDED) return lengthUS;
    int64_t p = (st == PAUSED ? pausedAtUS : nowUS) - startUS;
    return p < 0 ? 0 : p > lengthUS ? lengthUS : p;
}

void PlayerCore::produce(int64_t nowUS)
{
    if (st != PLAYING)
    {
        return;
    }
    while (savedNext < savedCount)
    {
        uint32_t h = head.load(std::memory_order_relaxed);
        if (h - tail.load(std::memory_order_acquire) >= QUEUE)
        {
            return;
        }
        q[h % QUEUE] = saved[savedNext++];
        q[h % QUEUE].us += startUS;
        head.store(h + 1, std::memory_order_release);
    }
    while (true)
    {
        if (!pending)
        {
            if (fileDone || !smf.next(next))
            {
                fileDone = true;
                if (smf.error() == Smf::READ)
                {
                    st = FAILED; // carte retiree...
                    flush();
                }
                else if (drained() && nowUS >= startUS + lengthUS)
                {
                    st = ENDED;
                    flush();
                }
                return;
            }
            pending = true;
        }
        int64_t at = startUS + next.us;
        uint32_t h = head.load(std::memory_order_relaxed);
        if (at > nowUS + LOOKAHEAD_US || h - tail.load(std::memory_order_acquire) >= QUEUE)
        {
            return;
        }
        uint8_t m = next.track < MAP_TRACKS ? trackMap[next.track] : 0;
        if (m == MUTE && (next.b[0] & 0xf0) != 0xb0)
        {
            pending = false; // piste muette (ses controleurs passent : coupures, pedale)
            continue;
        }
        Item& it = q[h % QUEUE];
        it.us = at;
        it.b[0] = m >= 1 && m <= 16 ? (uint8_t) ((next.b[0] & 0xf0) | (m - 1)) : next.b[0];
        it.b[1] = next.b[1];
        it.b[2] = next.b[2];
        it.len = next.len;
        head.store(h + 1, std::memory_order_release);
        pending = false;
    }
}
