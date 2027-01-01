#include "led_status.h"

#include "pico/stdlib.h"
#include "pico/time.h"

#ifdef KBD_WS2812_PIN
#include "led_rgb.h"
#else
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
#endif

// WS2812B receives green, red, blue in that order. Limit each channel to 15%.
#define LED_GREEN (38u << 16)
#define LED_RED   (38u << 8)
#define LED_YELLOW (LED_GREEN | LED_RED)

static led_state_t current_state;
static uint32_t state_started;
static uint32_t last_write;
static uint32_t last_refresh;
static uint32_t last_color;

static uint32_t now_ms(void) {
    return to_ms_since_boot(get_absolute_time());
}

void led_status_init(void) {
#ifdef KBD_WS2812_PIN
    led_rgb_init();
#else
    gpio_init(KBD_LED_PIN);
    gpio_set_dir(KBD_LED_PIN, GPIO_OUT);
#endif
    current_state = LED_STATE_KEYBOARD;
    last_refresh = state_started = now_ms();
    last_color = UINT32_MAX;
}

void led_status_set(led_state_t state) {
    if (current_state != state) {
        current_state = state;
        state_started = now_ms();
    }
    led_status_task();
}

void led_status_storage_write(void) {
    if (current_state != LED_STATE_STORAGE && current_state != LED_STATE_WRITING) {
        return;
    }
    last_write = now_ms();
    // Extend the hold time without restarting the blink on every sector.
    if (current_state != LED_STATE_WRITING) {
        state_started = last_write;
        current_state = LED_STATE_WRITING;
    }
    led_status_task();
}

static uint32_t status_color(uint32_t elapsed) {
    switch (current_state) {
        case LED_STATE_KEYBOARD:
        case LED_STATE_DONE:
            return LED_RED;
        case LED_STATE_STORAGE:
#ifdef KBD_WS2812_PIN
            return LED_GREEN;
#else
            return elapsed % 1000u < 500u ? LED_GREEN : 0;
#endif
        case LED_STATE_WRITING:
            // Start dark so even a one-sector write is visible from idle green.
            return elapsed % 200u < 100u ? 0 : LED_GREEN;
        case LED_STATE_COUNTDOWN:
#ifdef KBD_WS2812_PIN
            return elapsed % 1000u < 500u ? LED_RED : 0;
#else
            return elapsed % 500u < 250u ? LED_RED : 0;
#endif
        case LED_STATE_SENDING:
            return elapsed % 200u < 100u ? LED_RED : 0;
        case LED_STATE_ERROR:
            return elapsed % 1200u < 600u && elapsed % 240u < 120u ? LED_YELLOW : 0;
    }
    return 0;
}

void led_status_task(void) {
    const uint32_t now = now_ms();
    // Space 30 us WS2812 frames at least 1 ms apart across clock ticks.
    if (now - last_refresh < 2u) {
        return;
    }
    last_refresh = now;
    if (current_state == LED_STATE_WRITING && now - last_write >= 300u) {
        current_state = LED_STATE_STORAGE;
        state_started = now;
    }
    const uint32_t color = status_color(now - state_started);
    if (color == last_color) {
        return;
    }
    last_color = color;
#ifdef KBD_WS2812_PIN
    led_rgb_put(color);
#else
    gpio_put(KBD_LED_PIN, KBD_LED_ACTIVE_LOW ? !color : !!color);
#endif
}
