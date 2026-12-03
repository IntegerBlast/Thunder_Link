#include "Output.h"
#include "../safety/Safety.h"
#include "freertos/FreeRTOS.h"
#include "esp_attr.h"
#include "esp_timer.h"

Output Output::all[COIL_COUNT];

static portMUX_TYPE outMux = portMUX_INITIALIZER_UNLOCKED;

void Output::init(uint32_t ch)
{
    channel = ch;
    RMTOut::clear(seq);
    RMTOut::init(ch, PIN_OUTPUTS[ch], false, ISR, this);
    // Broche tenue a 0 hors RMT jusqu'a l'armement.
    RMTOut::forceLow(ch);
}

bool Output::configure(const CoilLimits& limits)
{
    if (Safety::isArmed(channel) || running)
    {
        return false;
    }
    portENTER_CRITICAL(&outMux);
    lim = limits.sanitized();
    budget.configure(lim, esp_timer_get_time());
    readIndex = writeIndex;
    portEXIT_CRITICAL(&outMux);
    return true;
}

Output::Stats Output::stats() const
{
    portENTER_CRITICAL(&outMux);
    Stats s = st;
    portEXIT_CRITICAL(&outMux);
    return s;
}

bool Output::push(const Pulse& p)
{
    bool ok = false;
    portENTER_CRITICAL(&outMux);
    uint32_t next = (writeIndex + 1) % SIZE;
    if (Safety::isArmed(channel) && next != readIndex)
    {
        queue[writeIndex] = p;
        writeIndex = next;
        ok = true;
        if (!running)
        {
            running = true;
            serve();
        }
    }
    portEXIT_CRITICAL(&outMux);
    return ok;
}

void IRAM_ATTR Output::ISR(void* arg)
{
    portENTER_CRITICAL_ISR(&outMux);
    ((Output*) arg)->serve();
    portEXIT_CRITICAL_ISR(&outMux);
}

void IRAM_ATTR Output::serve()
{
    if (!Safety::isArmed(channel))
    {
        readIndex = writeIndex;
        running   = false;
        return;
    }

    const int64_t nowUS = esp_timer_get_time() + LEAD_US;
    while (readIndex != writeIndex)
    {
        const int64_t startUS = queue[readIndex].startUS;
        uint32_t onUS = queue[readIndex].ontimeUS;

        int64_t waitUS = startUS - nowUS;
        if (waitUS > (int64_t) MAX_WAIT_US)
        {
            // Pas encore : attendre par morceaux, l'armement est revu a chaque
            // fois.
            RMTOut::clear(seq);
            RMTOut::add(seq, false, MAX_WAIT_US / 2);
            RMTOut::start(channel, seq);
            return;
        }

        readIndex = (readIndex + 1) % SIZE;

        if (waitUS < -MAX_LATE_US)
        {
            st.droppedLate++;
            continue;
        }
        if (waitUS < 0)
        {
            waitUS = 0;
        }
        if (onUS > lim.maxOntimeUS)
        {
            onUS = lim.maxOntimeUS;
        }
        // Plafond absolu, meme si les limites en memoire etaient abimees.
        if (onUS > HARD_MAX_ONTIME_US)
        {
            onUS = HARD_MAX_ONTIME_US;
        }
        if (onUS < MIN_ONTIME_US || onUS < lim.minOntimeUS)
        {
            continue;
        }
        const int64_t minOff = lim.minOfftimeUS > HARD_MIN_OFFTIME_US ? lim.minOfftimeUS : HARD_MIN_OFFTIME_US;
        if (nowUS + waitUS - lastEndUS < minOff)
        {
            // Decaler un peu si l'impulsion est simplement en retard, sinon
            // elle est trop proche de la precedente.
            int64_t earliest = lastEndUS + minOff - nowUS;
            if (earliest > waitUS + minOff || earliest > (int64_t) MAX_WAIT_US)
            {
                st.droppedOff++;
                continue;
            }
            waitUS = earliest;
        }
        if (!budget.take(nowUS + waitUS, onUS))
        {
            st.droppedDuty++;
            continue;
        }

        RMTOut::clear(seq);
        RMTOut::add(seq, false, (uint32_t) waitUS);
        RMTOut::add(seq, true, onUS);
        st.fired++;
        st.ontimeSumUS += onUS;
        RMTOut::start(channel, seq);
        // Apres le demarrage : le retard reel du RMT est inclus, l'offtime
        // calcule ensuite est toujours celui de la broche ou moins.
        lastEndUS = esp_timer_get_time() + LEAD_US + waitUS + onUS;
        return;
    }
    running = false;
}
