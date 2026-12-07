#include "Safety.h"
#include "../engine/Output.h"
#include "../engine/Qcw.h"
#include "../hal/RMTOut.h"
#include "freertos/FreeRTOS.h"
#include "esp_attr.h"

volatile uint32_t Safety::armed      = 0;
volatile uint32_t Safety::usable = (1u << COIL_COUNT) - 1;
volatile uint32_t Safety::tripped    = 0;
volatile uint32_t Safety::conditions = 0;
volatile bool Safety::qcw = false;
std::atomic<uint32_t> Safety::screenUS{0};
std::atomic<uint32_t> Safety::engineUS{0};
std::atomic<bool> Safety::screenSeen{false};
std::atomic<bool> Safety::engineSeen{false};
uint32_t Safety::estopOpenMS = 0;
bool Safety::estopOk = false;

static portMUX_TYPE safetyMux = portMUX_INITIALIZER_UNLOCKED;

void Safety::init()
{
    // Rien n'est confirme au demarrage : impossible d'armer.
    armed       = 0;
    tripped     = 0;
    conditions  = ESTOP | SCREEN_LOST | ENGINE;
    screenSeen  = false;
    engineSeen  = false;
    estopOpenMS = 0;
    estopOk     = false;
}

void IRAM_ATTR Safety::trip(uint32_t cause)
{
    portENTER_CRITICAL_SAFE(&safetyMux);
    tripped = tripped | cause;
    armed   = 0;
    for (uint32_t i = 0; i < COIL_COUNT; i++)
    {
        RMTOut::forceLow(i);
    }
    RMTOut::forceLow(Qcw::CH_ON);
    RMTOut::forceLow(Qcw::CH_BUCK);
    portEXIT_CRITICAL_SAFE(&safetyMux);
}

void Safety::tick(int64_t nowUS, bool estopClosed)
{
    // E-stop. L'ouverture doit durer (parasites) ; la fermeture aussi.
    if (estopClosed == estopOk)
    {
        estopOpenMS = 0;
    }
    else if (++estopOpenMS >= ESTOP_DEBOUNCE_MS)
    {
        estopOk     = estopClosed;
        estopOpenMS = 0;
    }

    uint32_t c = 0;
    const uint32_t now = (uint32_t) nowUS;
    // Difference signee : l'autre coeur peut avoir ecrit juste apres nowUS.
    if (!estopOk)
    {
        c |= ESTOP;
    }
    if (!screenSeen || (int32_t) (now - screenUS.load()) > (int32_t) SCREEN_TIMEOUT_US)
    {
        c |= SCREEN_LOST;
        screenSeen = false; // pas de retour par simple debordement du temps
    }
    if (!engineSeen || (int32_t) (now - engineUS.load()) > (int32_t) ENGINE_TIMEOUT_US)
    {
        c |= ENGINE;
        engineSeen = false;
    }

    portENTER_CRITICAL_SAFE(&safetyMux);
    conditions = c;
    bool stop = c && armed;
    portEXIT_CRITICAL_SAFE(&safetyMux);
    if (stop)
    {
        trip(c);
    }
}

bool Safety::acknowledge()
{
    portENTER_CRITICAL_SAFE(&safetyMux);
    bool ok = !conditions;
    if (ok)
    {
        tripped = 0;
    }
    portEXIT_CRITICAL_SAFE(&safetyMux);
    return ok;
}

Safety::ArmResult Safety::arm(uint32_t coil)
{
    if (coil >= COIL_COUNT)
    {
        return ArmResult::NOT_READY;
    }
    if (!((usable >> coil) & 1) || (qcw && coil == Qcw::BUCK_COIL))
    {
        return ArmResult::UNUSED; // bobine hors service (PARAMETRES > BOBINES), ou sortie du buck QCW
    }
    ArmResult r = ArmResult::OK;
    portENTER_CRITICAL_SAFE(&safetyMux);
    if (tripped)
    {
        r = ArmResult::TRIPPED;
    }
    else if (conditions)
    {
        r = ArmResult::NOT_READY;
    }
    else if (isArmed(coil))
    {
        r = ArmResult::OK;
    }
    else if (!Output::all[coil].idle() || (qcw && coil == Qcw::COIL && !Qcw::idle()))
    {
        // Une sequence interrompue se termine encore (broche coupee).
        r = ArmResult::BUSY;
    }
    else
    {
        // QCW : les broches restent a 0 jusqu'au depart d'un tir (startQcw).
        if (!(qcw && coil == Qcw::COIL))
        {
            RMTOut::connect(coil);
        }
        armed = armed | (1u << coil);
    }
    portEXIT_CRITICAL_SAFE(&safetyMux);
    return r;
}

void Safety::setUsable(uint32_t mask)
{
    usable = mask & ((1u << COIL_COUNT) - 1);
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if (!((usable >> c) & 1)) disarm(c);
    }
}

uint8_t Safety::outputs[COIL_COUNT] = {0, 1, 2, 3, 4, 5};

bool Safety::route(const uint8_t* output)
{
    uint32_t seen = 0;
    for (uint32_t c = 0; c < COIL_COUNT; c++)
    {
        if (output[c] >= COIL_COUNT || ((seen >> output[c]) & 1)) return false; // pas une permutation
        seen |= 1u << output[c];
    }
    bool ok = false;
    portENTER_CRITICAL_SAFE(&safetyMux);
    if (!armed)
    {
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            RMTOut::forceLow(c);
        }
        for (uint32_t c = 0; c < COIL_COUNT; c++)
        {
            outputs[c] = output[c];
            RMTOut::setPin(c, PIN_OUTPUTS[output[c]]);
        }
        // QCW : sorties de la bobine 2 (ontime) et de la bobine 3 (buck).
        RMTOut::setPin(Qcw::CH_ON, PIN_OUTPUTS[output[Qcw::COIL]]);
        RMTOut::setPin(Qcw::CH_BUCK, PIN_OUTPUTS[output[Qcw::BUCK_COIL]]);
        ok = true;
    }
    portEXIT_CRITICAL_SAFE(&safetyMux);
    return ok;
}

void Safety::disarm(uint32_t coil)
{
    if (coil >= COIL_COUNT)
    {
        return;
    }
    portENTER_CRITICAL_SAFE(&safetyMux);
    armed = armed & ~(1u << coil);
    RMTOut::forceLow(coil);
    if (qcw && (coil == Qcw::COIL || coil == Qcw::BUCK_COIL))
    {
        RMTOut::forceLow(Qcw::CH_ON);
        RMTOut::forceLow(Qcw::CH_BUCK);
    }
    portEXIT_CRITICAL_SAFE(&safetyMux);
}

bool Safety::setQcw(bool on)
{
    bool ok = false;
    portENTER_CRITICAL_SAFE(&safetyMux);
    if (!armed)
    {
        qcw = on;
        RMTOut::forceLow(Qcw::CH_ON);
        RMTOut::forceLow(Qcw::CH_BUCK);
        RMTOut::forceLow(Qcw::COIL);
        RMTOut::forceLow(Qcw::BUCK_COIL);
        ok = true;
    }
    portEXIT_CRITICAL_SAFE(&safetyMux);
    return ok;
}

bool Safety::startQcw(RMTOut::Sequence& on, RMTOut::Sequence& buck)
{
    bool ok = false;
    portENTER_CRITICAL_SAFE(&safetyMux);
    if (qcw && isArmed(Qcw::COIL) && !tripped && !conditions)
    {
        RMTOut::connect(Qcw::CH_ON);
        RMTOut::connect(Qcw::CH_BUCK);
        RMTOut::start(Qcw::CH_ON, on);
        RMTOut::start(Qcw::CH_BUCK, buck);
        ok = true;
    }
    portEXIT_CRITICAL_SAFE(&safetyMux);
    return ok;
}
