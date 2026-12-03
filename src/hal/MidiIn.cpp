#include "MidiIn.h"
#include "freertos/FreeRTOS.h"
#include "esp_attr.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/mcpwm_cap.h"

Buffer<uint8_t, 256> MidiIn::rx;
MIDIDecoder<MidiIn::TICKS_PER_BIT> MidiIn::decoder;
volatile uint32_t MidiIn::lastEdgeUS = 0;

static portMUX_TYPE midiMux = portMUX_INITIALIZER_UNLOCKED;

static bool IRAM_ATTR onCapture(mcpwm_cap_channel_handle_t, const mcpwm_capture_event_data_t* e, void*)
{
    MidiIn::onEdge(e->cap_value, e->cap_edge == MCPWM_CAP_EDGE_POS);
    return false;
}

bool MidiIn::init(int rxPin)
{
    mcpwm_cap_timer_handle_t timer = nullptr;
    mcpwm_capture_timer_config_t tc = {};
    tc.group_id = 0;
    tc.clk_src  = MCPWM_CAPTURE_CLK_SRC_DEFAULT;

    mcpwm_cap_channel_handle_t channel = nullptr;
    mcpwm_capture_channel_config_t cc = {};
    cc.gpio_num       = rxPin;
    cc.prescale       = 1;
    cc.intr_priority  = 3;
    cc.flags.pos_edge = true;
    cc.flags.neg_edge = true;

    mcpwm_capture_event_callbacks_t cb = {};
    cb.on_cap = onCapture;
    uint32_t hz = 0;
    bool ok = mcpwm_new_capture_timer(&tc, &timer) == ESP_OK
           && mcpwm_new_capture_channel(timer, &cc, &channel) == ESP_OK
           && mcpwm_capture_channel_register_event_callbacks(channel, &cb, nullptr) == ESP_OK
           && mcpwm_capture_channel_enable(channel) == ESP_OK
           && mcpwm_capture_timer_enable(timer) == ESP_OK
           && mcpwm_capture_timer_get_resolution(timer, &hz) == ESP_OK
           && hz == TICKS_PER_BIT * 31250
           && mcpwm_capture_timer_start(timer) == ESP_OK;
    // Repos haut si rien n'est branche.
    gpio_set_pull_mode((gpio_num_t) rxPin, GPIO_PULLUP_ONLY);
    return ok;
}

void IRAM_ATTR MidiIn::onEdge(uint32_t ticks, bool level)
{
    portENTER_CRITICAL_ISR(&midiMux);
    uint8_t b;
    if (decoder.edge(ticks, level, b))
    {
        rx.add(b);
    }
    lastEdgeUS = (uint32_t) esp_timer_get_time();
    portEXIT_CRITICAL_ISR(&midiMux);
}

void MidiIn::poll()
{
    if (!decoder.isActive())
    {
        return;
    }
    portENTER_CRITICAL(&midiMux);
    uint8_t b;
    if ((uint32_t) esp_timer_get_time() - lastEdgeUS > 352 && decoder.timeout(b))
    {
        rx.add(b);
    }
    portEXIT_CRITICAL(&midiMux);
}
