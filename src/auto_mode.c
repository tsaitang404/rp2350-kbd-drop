#include "app_mode.h"

#include <string.h>

#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "hardware/sync.h"
#include "kbd_config.h"
#include "led_status.h"

#define PAGE_COUNT (KBD_CONFIG_SECTOR_SIZE / KBD_FLASH_PAGE_SIZE)

_Static_assert(PAGE_COUNT % 2 == 0, "A full log must end in keyboard mode");

// One new page per enumerated session. Even slots record storage, odd slots
// keyboard. An erased sector, a different layout or a torn log starts safely
// in storage. Start a fresh cycle when upgrading from KBM1 or the v0.2.0
// KBA2 log so existing files cannot be typed immediately after the upgrade.
static const uint8_t *const log_start = (const uint8_t *)(XIP_BASE + KBD_CONFIG_OFFSET);
static unsigned slot;
static enum { WAIT_USB, WAIT_DELAY, FINISHED } phase;
static uint64_t send_at;

static void make_page(uint32_t *page, unsigned index) {
    memset(page, 0xff, KBD_FLASH_PAGE_SIZE);
    page[0] = 0x4b424133u; // KBA3
    page[1] = KBD_STORAGE_OFFSET;
    page[2] = KBD_STORAGE_BYTES;
    page[3] = index;
    page[4] = ~index;
}

static unsigned next_slot(void) {
    uint32_t page[KBD_FLASH_PAGE_SIZE / sizeof(uint32_t)];
    for (unsigned i = 0; i < PAGE_COUNT; ++i) {
        make_page(page, i);
        const unsigned offset = i * KBD_FLASH_PAGE_SIZE;
        if (memcmp(log_start + offset, page, sizeof(page)) == 0) {
            continue;
        }
        for (unsigned j = offset; j < KBD_CONFIG_SECTOR_SIZE; ++j) {
            if (log_start[j] != 0xff) {
                return PAGE_COUNT;
            }
        }
        return i;
    }
    return PAGE_COUNT;
}

static bool append_session(void) {
    uint32_t page[KBD_FLASH_PAGE_SIZE / sizeof(uint32_t)];
    make_page(page, slot);
    const unsigned offset = slot * KBD_FLASH_PAGE_SIZE;
    const uint32_t irq = save_and_disable_interrupts();
    flash_range_program(KBD_CONFIG_OFFSET + offset, (const uint8_t *)page, sizeof(page));
    restore_interrupts(irq);
    return memcmp(log_start + offset, page, sizeof(page)) == 0;
}

app_mode_t auto_mode_boot(bool power_on) {
    phase = WAIT_USB;
    send_at = 0;
    slot = next_slot();
    if (slot == PAGE_COUNT) {
        // Recycle before starting USB. A power loss here defaults to storage.
        const uint32_t irq = save_and_disable_interrupts();
        flash_range_erase(KBD_CONFIG_OFFSET, KBD_CONFIG_SECTOR_SIZE);
        restore_interrupts(irq);
        slot = next_slot();
        if (slot != 0) {
            // Report the failure after the status LED has been initialized.
            slot = PAGE_COUNT;
            return APP_MODE_STORAGE;
        }
    }
    if (slot % 2 == 0) {
        return APP_MODE_STORAGE;
    }
    // RESET, watchdog and software reboots never start typing. The previous
    // storage session already reserved keyboard mode for the next cold plug.
    if (!power_on) {
        phase = FINISHED;
        return APP_MODE_STORAGE;
    }
    return APP_MODE_KEYBOARD;
}

void auto_mode_usb_reset(void) {
    if (phase == WAIT_DELAY && send_at) {
        send_at = 0;
        led_status_set(LED_STATE_KEYBOARD);
    }
}

bool auto_mode_should_send(bool ready, uint64_t now_us, uint32_t delay_ms) {
    if (phase == FINISHED) {
        return false;
    }
    if (!ready) {
        auto_mode_usb_reset();
        return false;
    }
    if (phase == WAIT_USB) {
        // Never start output unless the next power-up will return to storage.
        if (slot >= PAGE_COUNT || !append_session()) {
            phase = FINISHED;
            led_status_set(LED_STATE_ERROR);
            return false;
        }
        if (slot % 2 == 0) {
            phase = FINISHED;
            return false;
        }
        phase = WAIT_DELAY;
    }
    if (!send_at) {
        send_at = now_us + (uint64_t)delay_ms * 1000u;
        led_status_set(LED_STATE_COUNTDOWN);
    }
    if (now_us < send_at) {
        return false;
    }
    phase = FINISHED; // A failed or interrupted file transfer must not replay.
    return true;
}
