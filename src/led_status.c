#include "led_status.h"

#include "pico/stdlib.h"
#include "pico/time.h"

#ifndef KBD_LED_PIN
#ifdef PICO_DEFAULT_LED_PIN
#define KBD_LED_PIN PICO_DEFAULT_LED_PIN
#else
#define KBD_LED_PIN 25
#endif
#endif

#ifndef KBD_LED_ACTIVE_LOW
#define KBD_LED_ACTIVE_LOW 0
#endif

static led_state_t current_state;
static absolute_time_t state_started;
static bool led_on;

static void write_led(bool on) {
    led_on = on;
    gpio_put(KBD_LED_PIN, KBD_LED_ACTIVE_LOW ? !on : on);
}

void led_status_init(void) {
    gpio_init(KBD_LED_PIN);
    gpio_set_dir(KBD_LED_PIN, GPIO_OUT);
    current_state = LED_STATE_KEYBOARD;
    state_started = get_absolute_time();
    write_led(true);
}

void led_status_set(led_state_t state) {
    current_state = state;
    state_started = get_absolute_time();
    write_led(state == LED_STATE_KEYBOARD || state == LED_STATE_DONE);
}

void led_status_task(void) {
    const uint32_t elapsed = to_ms_since_boot(get_absolute_time()) -
                             to_ms_since_boot(state_started);
    switch (current_state) {
        case LED_STATE_KEYBOARD:
        case LED_STATE_DONE:
            write_led(true);
            break;
        case LED_STATE_STORAGE:
            write_led((elapsed / 500u) % 2u == 0u);
            break;
        case LED_STATE_SENDING:
            write_led((elapsed / 100u) % 2u == 0u);
            break;
        case LED_STATE_ERROR:
            // Three short flashes followed by a pause.
            if (elapsed % 1200u < 700u) {
                write_led(((elapsed / 120u) % 2u) == 0u);
            } else {
                write_led(false);
            }
            break;
    }
}
