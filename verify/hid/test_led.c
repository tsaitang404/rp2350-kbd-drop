#include <assert.h>
#include <stdio.h>
#include "keyboard.h"
#include "led_rgb.h"
#include "led_status.h"
#include "pico/time.h"

uint64_t mock_us;
static uint32_t pixel;
static unsigned frames;
static uint64_t last_frame;

enum { DARK = 0, RED = 0x002600, GREEN = 0x260000, YELLOW = 0x262600 };

void led_rgb_init(void) {
    pixel = UINT32_MAX;
    frames = 0;
}

void led_rgb_put(uint32_t grb) {
    assert(!frames || mock_us - last_frame >= 1000);
    assert(grb != pixel);
    ++frames;
    last_frame = mock_us;
    pixel = grb;
}

static void advance(unsigned ms, uint32_t expected) {
    mock_us += ms * 1000u;
    led_status_task();
    assert(pixel == expected);
}

void test_led_status(void) {
    // Cross the uint32_t millisecond rollover during the write burst.
    mock_us = ((uint64_t)UINT32_MAX - 1499u) * 1000u;
    led_status_init();
    led_status_set(LED_STATE_STORAGE);
    for (int i = 0; i < 100; ++i) {
        advance(10, GREEN);
    }
    assert(frames == 1);
    for (int ms = 0; ms < 1000; ms += 10) {
        led_status_storage_write();
        advance(10, (ms + 10) % 200 < 100 ? DARK : GREEN);
    }
    led_status_storage_write();
    advance(298, DARK);
    advance(2, GREEN);
    advance(1000, GREEN);
    led_status_storage_write();
    advance(2, DARK);
    advance(98, GREEN);
    advance(100, DARK);
    advance(100, GREEN);

    led_status_set(LED_STATE_COUNTDOWN);
    for (int ms = 10; ms < 3000; ms += 10) {
        advance(10, ms % 1000 < 500 ? RED : DARK);
    }
    mock_us += 10000;
    const unsigned before = frames;
    led_status_set(LED_STATE_SENDING);
    const uint64_t start = mock_us;
    for (int i = 0; i < 250; ++i) {
        assert(keyboard_send_ascii_byte('a'));
    }
    // Only the HID service loop can refresh the LED during this second.
    assert(mock_us - start == 1000000 && frames - before == 10 && pixel == DARK);
    led_status_set(LED_STATE_DONE);
    advance(2, RED);
    advance(1000, RED);

    led_status_set(LED_STATE_ERROR);
    led_status_storage_write();
    for (int ms = 10; ms <= 2400; ms += 10) {
        if (ms % 100 == 0) led_status_set(LED_STATE_ERROR);
        int t = ms % 1200;
        bool lit = t < 120 || (t >= 240 && t < 360) || (t >= 480 && t < 600);
        advance(10, lit ? YELLOW : DARK);
    }
    puts("RGB: idle, continuous writes, 300 ms hold, countdown, HID output, done and error passed");
}
