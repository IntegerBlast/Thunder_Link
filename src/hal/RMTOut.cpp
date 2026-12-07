/*
 * RMTOut.cpp
 *
 * ESP32 only. See header.
 *
 * Accesses the registers directly since the IDF RMT driver is neither fast
 * enough to be restarted for every single pulse nor usable while the flash
 * is being written.
 */

#include "RMTOut.h"
#include "sdkconfig.h"

#ifndef CONFIG_IDF_TARGET_ESP32
#error "Only the classic ESP32 has the 8 RMT transmitters required. Select an ESP32 (not S2/S3/C3/...) board."
#endif

#include "esp_attr.h"
#include "esp_intr_alloc.h"
#include "esp_rom_gpio.h"
#include "esp_private/periph_ctrl.h"
#include "driver/gpio.h"
#include "soc/rmt_struct.h"
#include "soc/gpio_struct.h"
#include "soc/gpio_sig_map.h"
#include "soc/periph_defs.h"
#include "soc/soc.h"


void   (*RMTOut::callbacks[CHANNELS])(void*) = {};
void*    RMTOut::args[CHANNELS] = {};
int8_t   RMTOut::pins[CHANNELS] = {-1, -1, -1, -1, -1, -1, -1, -1};
bool     RMTOut::idleLevels[CHANNELS] = {};

// RMT memory: 64 words per channel
static inline __attribute__((always_inline)) volatile uint32_t* rmtMem(uint32_t channel)
{
    return (volatile uint32_t*) (0x3ff56800 + channel * 64 * 4);
}


void RMTOut::init(uint32_t channel, int pin, bool idleLevel, void (*doneISR)(void*), void* arg)
{
    static bool moduleReady = false;
    if (!moduleReady)
    {
        moduleReady = true;
        periph_module_enable(PERIPH_RMT_MODULE);
        periph_module_reset(PERIPH_RMT_MODULE);
        RMT.int_ena.val = 0;
        RMT.int_clr.val = 0xffffffff;
        // Direct memory access instead of FIFO. No wrap around: the hardware
        // can't loop over stale data.
        RMT.apb_conf.fifo_mask      = 1;
        RMT.apb_conf.mem_tx_wrap_en = 0;
        esp_intr_alloc(ETS_RMT_INTR_SOURCE, ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVEL3, isr, nullptr, nullptr);
    }

    callbacks[channel]  = doneISR;
    args[channel]       = arg;
    pins[channel]       = pin;
    idleLevels[channel] = idleLevel;

    RMT.conf_ch[channel].conf0.mem_pd        = 0;
    RMT.conf_ch[channel].conf0.clk_en        = 1;
    RMT.conf_ch[channel].conf0.div_cnt       = 80; // 80MHz APB => 1us
    RMT.conf_ch[channel].conf0.mem_size      = 1;
    RMT.conf_ch[channel].conf0.carrier_en    = 0;
    RMT.conf_ch[channel].conf1.rx_en         = 0;
    RMT.conf_ch[channel].conf1.mem_owner     = 0; // Transmitter
    RMT.conf_ch[channel].conf1.tx_conti_mode = 0;
    RMT.conf_ch[channel].conf1.ref_always_on = 1; // APB clock
    RMT.conf_ch[channel].conf1.idle_out_lv   = idleLevel;
    RMT.conf_ch[channel].conf1.idle_out_en   = 1;
    RMT.conf_ch[channel].conf1.ref_cnt_rst   = 1;
    RMT.conf_ch[channel].conf1.ref_cnt_rst   = 0;
    rmtMem(channel)[0] = 0;

    RMT.int_clr.val = 0b111u << (channel * 3);
    RMT.int_ena.val = RMT.int_ena.val | (1u << (channel * 3)); // TX end

    gpio_set_level((gpio_num_t) pin, idleLevel);
    gpio_set_direction((gpio_num_t) pin, GPIO_MODE_OUTPUT);
    gpio_set_drive_capability((gpio_num_t) pin, GPIO_DRIVE_CAP_3);
    esp_rom_gpio_pad_select_gpio(pin);
    esp_rom_gpio_connect_out_signal(pin, RMT_SIG_OUT0_IDX + channel, false, false);
}

void IRAM_ATTR RMTOut::start(uint32_t channel, Sequence& s)
{
    volatile uint32_t* mem = rmtMem(channel);
    uint32_t words = (s.halves + 1) >> 1;
    for (uint32_t i = 0; i < words; i++)
    {
        mem[i] = s.words[i];
    }
    // End marker
    mem[words] = 0;

    RMT.conf_ch[channel].conf1.mem_rd_rst = 1;
    RMT.conf_ch[channel].conf1.mem_rd_rst = 0;
    RMT.conf_ch[channel].conf1.tx_start   = 1;
}

void IRAM_ATTR RMTOut::isr(void* arg)
{
    uint32_t status = RMT.int_st.val;
    RMT.int_clr.val = status;
    for (uint32_t channel = 0; channel < CHANNELS; channel++)
    {
        // Fin d'envoi, ou erreur sur un canal qui l'a activee (QCW) : le morceau est fini.
        if ((status & (5u << (channel * 3))) && callbacks[channel])
        {
            callbacks[channel](args[channel]);
        }
    }
}

void IRAM_ATTR RMTOut::forceLow(uint32_t channel)
{
    int pin = pins[channel];
    if (pin >= 0)
    {
        // Registers only: the GPIO driver functions are in flash.
        GPIO.out_w1tc = 1u << pin;
        GPIO.func_out_sel_cfg[pin].func_sel = SIG_GPIO_OUT_IDX;
    }
}

void RMTOut::setPin(uint32_t channel, int pin)
{
    forceLow(channel); // l'ancienne broche : GPIO a 0
    pins[channel] = (int8_t) pin;
    forceLow(channel); // la nouvelle aussi, jusqu'a l'armement
}

void RMTOut::connect(uint32_t channel)
{
    if (pins[channel] >= 0)
    {
        GPIO.func_out_sel_cfg[pins[channel]].func_sel = RMT_SIG_OUT0_IDX + channel;
    }
}
