#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "app_mode.h"
#include "hardware/flash.h"
#include "kbd_config.h"
#include "led_status.h"

uint8_t fake_flash[KBD_CONFIG_OFFSET + KBD_CONFIG_SECTOR_SIZE];
int interrupts_disabled;
static unsigned erases, writes;
static bool tear_write, fail_erase;
static led_state_t led;

void led_status_set(led_state_t state) {
    led = state;
}

void flash_range_erase(uint32_t offset, size_t count) {
    assert(interrupts_disabled && offset == 0xff000 && count == 4096);
    ++erases;
    if (!fail_erase) {
        memset(fake_flash + offset, 0xff, count);
    }
}

void flash_range_program(uint32_t offset, const uint8_t *data, size_t count) {
    assert(interrupts_disabled && count == 256 && offset % count == 0);
    assert(offset >= 0xff000 && offset + count <= 0x100000);
    ++writes;
    for (size_t i = 0; i < count; ++i) {
        assert(fake_flash[offset + i] == 0xff);
        if (!tear_write || i < 7) {
            fake_flash[offset + i] = data[i];
        }
    }
}

static bool poll_default(bool ready, uint64_t now_us) {
    return auto_mode_should_send(ready, now_us, KBD_DEFAULT_DELAY_MS);
}

static void storage_session(bool power_on) {
    assert(auto_mode_boot(power_on) == APP_MODE_STORAGE);
    assert(!poll_default(false, 0));
    assert(!poll_default(true, 10000));
    assert(!poll_default(true, 9000000));
    auto_mode_usb_reset();
    assert(!poll_default(true, 20000000));
    assert(!interrupts_disabled);
}

int main(void) {
    uint8_t *log = fake_flash + KBD_CONFIG_OFFSET;
    memset(log, 0xff, KBD_CONFIG_SECTOR_SIZE);
    assert(auto_mode_boot(true) == APP_MODE_STORAGE);
    assert(!poll_default(false, 10000000));
    assert(writes == 0); // Power without USB configuration consumes no turn.

    for (unsigned n = 0; n < 128; ++n) {
        storage_session(true);
        assert(writes == n * 2 + 1);
        assert(auto_mode_boot(true) == APP_MODE_KEYBOARD);
        const uint64_t start = (uint64_t)UINT32_MAX - 100;
        assert(!poll_default(false, start - 1));
        assert(!poll_default(true, start));
        assert(led == LED_STATE_COUNTDOWN);
        assert(!poll_default(true, start + 2999999));
        assert(poll_default(true, start + 3000000));
        auto_mode_usb_reset();
        assert(!poll_default(false, start + 3100000));
        assert(!poll_default(true, start + 4000000));
        assert(!poll_default(true, start + 8000000));
        assert(writes == n * 2 + 2 && !interrupts_disabled);
    }
    assert(erases == 15 && writes == 256);

    // Rolling over, resetting and reconnecting during a countdown.
    storage_session(true);
    storage_session(false);
    assert(writes == 257 && erases == 16);
    assert(auto_mode_boot(true) == APP_MODE_KEYBOARD);
    assert(!poll_default(false, 6000000));
    assert(auto_mode_boot(true) == APP_MODE_KEYBOARD);
    assert(!poll_default(true, 0));
    assert(!poll_default(false, 2900000));
    assert(!poll_default(true, 4000000));
    assert(!poll_default(true, 6999999));
    auto_mode_usb_reset();
    assert(!poll_default(true, 7000000));
    assert(!poll_default(true, 9999999));
    assert(poll_default(true, 10000000));
    assert(writes == 258);

    // Removing the keyboard during the delay must also return to storage.
    storage_session(true);
    assert(auto_mode_boot(true) == APP_MODE_KEYBOARD);
    assert(!poll_default(true, 0));
    storage_session(true);

    tear_write = true;
    assert(auto_mode_boot(true) == APP_MODE_KEYBOARD);
    assert(!poll_default(true, 0));
    assert(led == LED_STATE_ERROR);
    assert(!poll_default(true, 3000000));
    tear_write = false;
    storage_session(true);
    assert(erases == 17);

    // The manual firmware's valid storage record must not enable typing.
    const uint32_t old[] = {KBD_CONFIG_MAGIC, 1, APP_MODE_STORAGE,
                            KBD_CONFIG_MAGIC ^ 1 ^ APP_MODE_STORAGE ^ 0xA55A3CC3u};
    memcpy(log, old, sizeof(old));
    fail_erase = true;
    const unsigned before = writes;
    led = LED_STATE_STORAGE;
    storage_session(true);
    assert(writes == before && led == LED_STATE_ERROR);
    fail_erase = false;
    storage_session(false);
    assert(writes == before + 1 && auto_mode_boot(true) == APP_MODE_KEYBOARD);
    assert(!auto_mode_should_send(true, 1100, 4500));
    assert(!auto_mode_should_send(true, 4501099, 4500));
    assert(auto_mode_should_send(true, 4501100, 4500));

    // A v0.2.0 storage session would normally arm keyboard on cold power.
    // The first boot of this version must stay in storage and start fresh.
    memset(log, 0xff, KBD_CONFIG_SECTOR_SIZE);
    const uint32_t v020[] = {0x4b424132u, KBD_STORAGE_OFFSET, KBD_STORAGE_BYTES, 0, ~0u};
    memcpy(log, v020, sizeof(v020));
    unsigned old_erases = erases;
    storage_session(true);
    assert(erases == old_erases + 1);
    assert(auto_mode_boot(true) == APP_MODE_KEYBOARD);
    puts("Auto mode: 256 sessions, 3 s timer, USB resets and flash recovery passed");
}
