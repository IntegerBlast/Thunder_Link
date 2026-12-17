/*
 * Thunder Link (Interrupteur V2) pour ESP32. Voir docs/DEVELOPPEMENT.md
 *
 * Coeur 1 : signal uniquement. Coeur 0 : surveillance et ecran.
 */

#include "src/Config.h"
#include "src/engine/Engine.h"
#include "src/engine/Output.h"
#include "src/safety/Safety.h"
#include "src/hal/MidiIn.h"
#include "src/net/Net.h"
#include "src/player/Player.h"
#include "src/ui/UI.h"
#include "src/config/Settings.h"
#include "esp_log.h"
#include "esp_rom_gpio.h"
#include "esp_rom_sys.h"
#include "esp_timer.h"
#include "driver/gpio.h"
#include "driver/uart.h"

#include "esp_system.h"

// Interface sur le tas (memoire interne), creee avant setup() : la DRAM statique est pleine.
static UI& ui = *new UI(); // () : tout a zero, comme une variable globale
static bool stored = false;

class NextionPort : public Port
{
public:
    void begin()
    {
        uart_config_t c = {};
        c.baud_rate  = 115200; // vitesse de demarrage de l'ecran ; Screen passe ensuite a 921600
        c.data_bits  = UART_DATA_8_BITS;
        c.parity     = UART_PARITY_DISABLE;
        c.stop_bits  = UART_STOP_BITS_1;
        c.flow_ctrl  = UART_HW_FLOWCTRL_DISABLE;
        c.source_clk = UART_SCLK_DEFAULT;
        ESP_ERROR_CHECK(uart_driver_install(UART_NUM_2, 1024, 2048, 0, nullptr, 0));
        ESP_ERROR_CHECK(uart_param_config(UART_NUM_2, &c));
        ESP_ERROR_CHECK(uart_set_pin(UART_NUM_2, PIN_NEXTION_TX, PIN_NEXTION_RX, UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE));
        gpio_set_pull_mode((gpio_num_t) PIN_NEXTION_RX, GPIO_PULLUP_ONLY);
    }
    void setBaud(uint32_t b) override { uart_set_baudrate(UART_NUM_2, b); }
    void drain() override { uart_wait_tx_done(UART_NUM_2, pdMS_TO_TICKS(100)); }
    int read() override
    {
        uint8_t b;
        return uart_read_bytes(UART_NUM_2, &b, 1, 0) == 1 ? b : -1;
    }
    void write(const uint8_t* data, size_t n) override
    {
        if (n)
        {
            uart_write_bytes(UART_NUM_2, data, n);
        }
    }
};
static NextionPort nextionPort;

static void safetyTick(void*)
{
#if ESTOP_FITTED
    bool closed = gpio_get_level((gpio_num_t) PIN_ESTOP);
#else
    bool closed = true;
#endif
    Safety::tick(esp_timer_get_time(), closed);
}

static void uiTask(void*)
{
    nextionPort.begin();
    ui.begin(&nextionPort);
    while (true)
    {
        int64_t now = esp_timer_get_time();
        ui.loop(now);
        // Etat par USB, seulement sur demande (sysex F0 7D 01 F7) : l'USB est MIDI.
        if (Engine::takeStateRequest())
        {
            esp_rom_printf("V2 prof=%u%s estop=%s t=%u ecran=%d rx=%u rep=%u err=%u rst=%u arme=%x arret=%x cond=%x marche=%d usb=%u din=%u voix=%u boucle=%u libre=%u coupes=%u perdus=%u wifi=%d clients=%u mini=%u\n",
                           (unsigned) Settings::count(), stored ? "" : "(defaut)", ESTOP_FITTED ? "oui" : "DESACTIVE", (unsigned) (now / 1000000), ui.screen.stateCode(), (unsigned) ui.screen.rxBytes, (unsigned) ui.screen.replyOK,
                           (unsigned) ui.screen.errors, (unsigned) ui.screen.restarts, (unsigned) Safety::armedMask(),
                           (unsigned) Safety::tripCauses(), (unsigned) Safety::activeConditions(), (int) Engine::isRunning(),
                           (unsigned) Engine::bytes(Engine::USB), (unsigned) Engine::bytes(Engine::DIN), (unsigned) Engine::voices(),
                           (unsigned) Engine::worstLoopUS(), (unsigned) esp_get_free_heap_size(), (unsigned) ui.screen.clipped, (unsigned) ui.screen.overflow, (int) Net::state(), (unsigned) Net::clients(), (unsigned) esp_get_minimum_free_heap_size());
        }
        vTaskDelay(1);
    }
}

void setup()
{
    // Sorties a 0 avant toute autre chose.
    for (uint32_t i = 0; i < COIL_COUNT; i++)
    {
        gpio_set_pull_mode((gpio_num_t) PIN_OUTPUTS[i], GPIO_PULLDOWN_ONLY);
        gpio_set_level((gpio_num_t) PIN_OUTPUTS[i], 0);
        gpio_set_direction((gpio_num_t) PIN_OUTPUTS[i], GPIO_MODE_OUTPUT);
        esp_rom_gpio_pad_select_gpio(PIN_OUTPUTS[i]);
    }
    esp_log_level_set("*", ESP_LOG_NONE);
    gpio_set_direction((gpio_num_t) PIN_ESTOP, GPIO_MODE_INPUT);

    Safety::init();
    for (uint32_t i = 0; i < COIL_COUNT; i++)
    {
        Output::all[i].init(i);
    }
    Qcw::init(); // canaux RMT 6 et 7 (QCW), broches tenues a 0
    stored = Settings::init();
    {
        uint8_t out[COIL_COUNT];
        Settings::outputs(out);
        Safety::route(out); // cablage enregistre (tout est desarme)
    }
    Engine::init();

    esp_timer_create_args_t args = {};
    args.callback = safetyTick;
    args.name     = "safety";
    esp_timer_handle_t timer;
    ESP_ERROR_CHECK(esp_timer_create(&args, &timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(timer, 1000));

    // MIDI USB : UART0 de la carte, 115200 bauds.
    uart_config_t uc = {};
    uc.baud_rate  = 115200;
    uc.data_bits  = UART_DATA_8_BITS;
    uc.parity     = UART_PARITY_DISABLE;
    uc.stop_bits  = UART_STOP_BITS_1;
    uc.flow_ctrl  = UART_HW_FLOWCTRL_DISABLE;
    uc.source_clk = UART_SCLK_DEFAULT;
    ESP_ERROR_CHECK(uart_driver_install(UART_NUM_0, 2048, 0, 0, nullptr, 0));
    ESP_ERROR_CHECK(uart_param_config(UART_NUM_0, &uc));
    uart_set_rx_timeout(UART_NUM_0, 2);
    uart_set_rx_full_threshold(UART_NUM_0, 8);
    if (!MidiIn::init(PIN_MIDI_RX))
    {
        Safety::trip(Safety::INTERNAL);
    }

    Net::begin(); // eteint jusqu'a la demande
    Player::begin();
    xTaskCreatePinnedToCore(uiTask, "ui", 8192, nullptr, 3, nullptr, 0);
}

void loop()
{
    while (true)
    {
        int64_t now = esp_timer_get_time();
        uint8_t buf[64];
        // Au plus 128 octets par tour : 115200 bauds en donnent 12.
        for (int k = 0; k < 2; k++)
        {
            int n = uart_read_bytes(UART_NUM_0, buf, sizeof(buf), 0);
            for (int i = 0; i < n; i++)
            {
                Engine::midiByte(Engine::USB, buf[i], now);
            }
            if (n < (int) sizeof(buf)) break;
        }
        MidiIn::poll();
        for (int c, k = 0; k < 64 && (c = MidiIn::read()) >= 0; k++)
        {
            Engine::midiByte(Engine::DIN, (uint8_t) c, now);
        }
        Player::drain(now);
        Engine::loop(now);
        delay(1);
    }
}
