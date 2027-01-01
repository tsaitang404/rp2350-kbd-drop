#include "led_rgb.h"

#include "hardware/clocks.h"
#include "hardware/pio.h"
#include "led_rgb.pio.h"

static PIO port;
static uint sm;

void led_rgb_init(void) {
    uint offset;
    if (!pio_claim_free_sm_and_add_program_for_gpio_range(
            &led_rgb_program, &port, &sm, &offset, KBD_WS2812_PIN, 1, true)) {
        port = NULL;
        return;
    }

    pio_sm_config config = led_rgb_program_get_default_config(offset);
    sm_config_set_out_pins(&config, KBD_WS2812_PIN, 1);
    sm_config_set_set_pins(&config, KBD_WS2812_PIN, 1);
    sm_config_set_out_shift(&config, false, true, 24);
    sm_config_set_clkdiv(&config, (float)clock_get_hz(clk_sys) / 20000000.0f);
    pio_sm_init(port, sm, offset, &config);
    pio_gpio_init(port, KBD_WS2812_PIN);
    pio_sm_set_consecutive_pindirs(port, sm, KBD_WS2812_PIN, 1, true);
    pio_sm_set_enabled(port, sm, true);
}

void led_rgb_put(uint32_t grb) {
    if (port) {
        pio_sm_put(port, sm, grb << 8);
    }
}
