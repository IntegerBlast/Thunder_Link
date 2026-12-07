#include "Qcw.h"
#include "../safety/Safety.h"
#include "freertos/FreeRTOS.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include <stdlib.h>
#if __has_include("soc/rmt_struct.h")
#include "soc/rmt_struct.h"
#define QCW_RMT_REGS 1
#endif
#if __has_include("esp_heap_caps.h")
#include "esp_heap_caps.h"
#endif

QcwParams Qcw::cur;
uint32_t  Qcw::pos = 0, Qcw::acc = 0, Qcw::endUS = 0;
int64_t   Qcw::startUS = 0;
volatile bool Qcw::onBusy = false, Qcw::buckBusy = false;
volatile uint32_t Qcw::shotCount = 0, Qcw::onSum = 0, Qcw::rescueCount = 0;
RMTOut::Sequence* Qcw::seqBuck = nullptr;

static portMUX_TYPE qcwMux = portMUX_INITIALIZER_UNLOCKED;

static uint32_t clampU(uint32_t v, uint32_t lo, uint32_t hi) { return v < lo ? lo : (v > hi ? hi : v); }

QcwParams QcwParams::sanitized() const
{
    QcwParams s;
    s.onTimeUS  = clampU(onTimeUS, MIN_ON_US, QCW_MAX_ON_US);
    s.downPct   = clampU(downPct, MIN_DOWN_PCT, MAX_DOWN_PCT);
    s.wick      = clampU(wick, MIN_WICK, QCW_MAX_WICK);
    s.amplitude = clampU(amplitude, 0, QCW_MAX_LEVEL - s.wick);
    s.bps       = clampU(bps, MIN_BPS, MAX_BPS);
    return s;
}

void Qcw::init()
{
    if (!seqBuck)
    {
        // Memoire interne : lue sous interruption.
#if __has_include("esp_heap_caps.h")
        seqBuck = (RMTOut::Sequence*) heap_caps_malloc(sizeof(RMTOut::Sequence), MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
#else
        seqBuck = (RMTOut::Sequence*) malloc(sizeof(RMTOut::Sequence));
#endif
        if (seqBuck) RMTOut::clear(*seqBuck); // sinon : aucun tir (fire refuse)
    }
    // Broches de la bobine 2 et de la bobine 3 (Safety::route les suit ensuite).
    RMTOut::init(CH_ON, PIN_OUTPUTS[COIL], false, isrOn, nullptr);
    RMTOut::init(CH_BUCK, PIN_OUTPUTS[BUCK_COIL], false, isrBuck, nullptr);
    RMTOut::forceLow(CH_ON);
    RMTOut::forceLow(CH_BUCK);
#ifdef QCW_RMT_REGS
    // Une erreur du RMT sur ces deux canaux finit aussi le morceau (voir RMTOut::isr).
    RMT.int_clr.val = (4u << (CH_ON * 3)) | (4u << (CH_BUCK * 3));
    RMT.int_ena.val = RMT.int_ena.val | (4u << (CH_ON * 3)) | (4u << (CH_BUCK * 3));
#endif
}

// Morceau suivant du PWM du buck depuis pos (au plus 61 periodes, ~2 ms). Le
// rapport cyclique reste exact en moyenne a 1 us pres : l'arrondi de chaque
// periode est reporte sur la suivante. Rend la duree du morceau (0 : fini).
uint32_t IRAM_ATTR Qcw::fillBuck()
{
    RMTOut::Sequence& s = *seqBuck;
    RMTOut::clear(s);
    uint32_t us = 0;
    while (pos < endUS && s.halves + 2 <= BUCK_HALVES)
    {
        acc += cur.level(pos) * PERIOD_US;
        uint32_t hi = acc / 255;
        if (hi > PERIOD_US) hi = PERIOD_US;
        acc -= hi * 255;
        RMTOut::add(s, true, hi);
        RMTOut::add(s, false, PERIOD_US - hi);
        pos += PERIOD_US;
        us  += PERIOD_US;
    }
    return us;
}

Qcw::Fire Qcw::fire(const QcwParams& in)
{
    const QcwParams p = in.sanitized();
    if (!Safety::qcwMode() || !Safety::isArmed(COIL) || !seqBuck)
    {
        return Fire::NOT_ARMED;
    }
    if (!idle())
    {
        return Fire::BUSY;
    }
    if (shotCount && esp_timer_get_time() - startUS < (int64_t) QCW_MIN_PERIOD_US)
    {
        return Fire::TOO_SOON;
    }
    uint32_t on = p.onUS();
    if (on > QCW_MAX_ON_US)
    {
        on = QCW_MAX_ON_US; // plafond absolu, meme si le calcul etait faux
    }

    // Sur la pile : RMTOut::start la copie aussitot dans la memoire du RMT.
    RMTOut::Sequence seqOn;
    RMTOut::clear(seqOn);
    RMTOut::add(seqOn, false, QcwParams::ON_DELAY_US);
    RMTOut::add(seqOn, true, on);

    bool ok;
    portENTER_CRITICAL(&qcwMux);
    cur   = p;
    pos   = 0;
    acc   = 0;
    endUS = p.buckEndUS();
    fillBuck();
    onBusy = true;
    buckBusy = true;
    startUS = esp_timer_get_time();
    // Verification de l'armement et depart sous le verrou des arrets.
    ok = Safety::startQcw(seqOn, *seqBuck);
    if (ok)
    {
        shotCount = shotCount + 1;
        onSum = onSum + on;
    }
    else
    {
        onBusy = false;
        buckBusy = false;
    }
    portEXIT_CRITICAL(&qcwMux);
    return ok ? Fire::OK : Fire::NOT_ARMED;
}

void IRAM_ATTR Qcw::isrOn(void*)
{
    onBusy = false;
}

void IRAM_ATTR Qcw::isrBuck(void*)
{
    portENTER_CRITICAL_ISR(&qcwMux);
    bool more = false;
    if (Safety::qcwMode() && Safety::isArmed(COIL) && pos < endUS)
    {
        const int64_t at = esp_timer_get_time() - startUS;
        const uint32_t us = fillBuck();
        // Jamais de buck apres l'ontime : morceau qui finirait trop tard (retards
        // accumules anormaux) = fin du tir.
        if (us && at + (int64_t) us <= (int64_t) (endUS + QcwParams::ON_TAIL_US / 2))
        {
            RMTOut::start(CH_BUCK, *seqBuck);
            more = true;
        }
    }
    if (!more)
    {
        buckBusy = false;
    }
    portEXIT_CRITICAL_ISR(&qcwMux);
}

void Qcw::settle()
{
    if (idle() || esp_timer_get_time() - startUS < (int64_t) (QCW_MAX_ON_US + RESCUE_US))
    {
        return;
    }
    portENTER_CRITICAL(&qcwMux);
    if (!idle())
    {
        RMTOut::forceLow(CH_ON);
        RMTOut::forceLow(CH_BUCK);
#ifdef QCW_RMT_REGS
        RMT.conf_ch[CH_ON].conf1.tx_start   = 0;
        RMT.conf_ch[CH_BUCK].conf1.tx_start = 0;
        RMT.conf_ch[CH_ON].conf1.mem_rd_rst   = 1;
        RMT.conf_ch[CH_ON].conf1.mem_rd_rst   = 0;
        RMT.conf_ch[CH_BUCK].conf1.mem_rd_rst = 1;
        RMT.conf_ch[CH_BUCK].conf1.mem_rd_rst = 0;
#endif
        pos = endUS; // plus de morceau du buck, meme si une interruption arrive en retard
        onBusy = false;
        buckBusy = false;
        rescueCount = rescueCount + 1;
    }
    portEXIT_CRITICAL(&qcwMux);
}
