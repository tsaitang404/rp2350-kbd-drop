#include "app_mode.h"
#include "kbd_config.h"

#include <string.h>

#include "hardware/flash.h"
#include "hardware/regs/addressmap.h"
#include "pico/stdlib.h"

#if defined(PICO_RP2350)
#include "hardware/regs/powman.h"
#include "hardware/structs/powman.h"
#endif

typedef struct {
    uint32_t magic;
    uint32_t sequence;
    uint32_t mode;
    uint32_t checksum;
} mode_record_t;

static uint32_t record_checksum(const mode_record_t *record) {
    return record->magic ^ record->sequence ^ record->mode ^ 0xA55A3CC3u;
}

static bool record_valid(const mode_record_t *record) {
    return record->magic == KBD_CONFIG_MAGIC &&
           record->mode <= APP_MODE_STORAGE &&
           record->checksum == record_checksum(record);
}

static bool read_latest(app_mode_t *mode, uint32_t *sequence, int *slot) {
    const uint8_t *flash = (const uint8_t *)(XIP_BASE + KBD_CONFIG_OFFSET);
    const size_t slots = KBD_CONFIG_SECTOR_SIZE / sizeof(mode_record_t);
    bool found = false;
    mode_record_t latest = {0};
    int latest_slot = -1;

    for (size_t i = 0; i < slots; ++i) {
        mode_record_t record;
        memcpy(&record, flash + i * sizeof(record), sizeof(record));
        if (!record_valid(&record)) {
            continue;
        }
        if (!found || record.sequence > latest.sequence) {
            latest = record;
            latest_slot = (int)i;
            found = true;
        }
    }

    if (!found) {
        return false;
    }

    *mode = (app_mode_t)latest.mode;
    if (sequence) {
        *sequence = latest.sequence;
    }
    if (slot) {
        *slot = latest_slot;
    }
    return true;
}

static void write_record(app_mode_t mode) {
    static uint8_t sector[KBD_CONFIG_SECTOR_SIZE] __attribute__((aligned(4)));
    app_mode_t old_mode;
    uint32_t old_sequence = 0;
    int old_slot = -1;
    const bool have_old = read_latest(&old_mode, &old_sequence, &old_slot);

    if (have_old && old_mode == mode && old_slot >= 0) {
        return;
    }

    const uint8_t *flash = (const uint8_t *)(XIP_BASE + KBD_CONFIG_OFFSET);
    memcpy(sector, flash, sizeof(sector));

    int next_slot = old_slot + 1;
    if (next_slot < 0 || (size_t)next_slot >= sizeof(sector) / sizeof(mode_record_t)) {
        memset(sector, 0xff, sizeof(sector));
        next_slot = 0;
    }

    mode_record_t record = {
        .magic = KBD_CONFIG_MAGIC,
        .sequence = old_sequence + 1u,
        .mode = (uint32_t)mode,
        .checksum = 0,
    };
    record.checksum = record_checksum(&record);
    memcpy(sector + next_slot * sizeof(record), &record, sizeof(record));

    flash_range_erase(KBD_CONFIG_OFFSET, KBD_CONFIG_SECTOR_SIZE);
    flash_range_program(KBD_CONFIG_OFFSET, sector, KBD_CONFIG_SECTOR_SIZE);
}

bool mode_manager_is_run_reset(void) {
#if defined(PICO_RP2350)
    return (powman_hw->chip_reset & POWMAN_CHIP_RESET_HAD_RUN_LOW_BITS) != 0;
#else
    return false;
#endif
}

static void clear_run_reset_latch(void) {
#if defined(PICO_RP2350)
    hw_clear_bits(&powman_hw->chip_reset,
                  POWMAN_PASSWORD_BITS | POWMAN_CHIP_RESET_HAD_RUN_LOW_BITS);
#endif
}

app_mode_t mode_manager_boot(void) {
    const bool run_reset = mode_manager_is_run_reset();
    app_mode_t previous = APP_MODE_KEYBOARD;
    uint32_t sequence;
    int slot;
    (void)read_latest(&previous, &sequence, &slot);

    app_mode_t selected;
    if (run_reset) {
        selected = previous == APP_MODE_KEYBOARD ? APP_MODE_STORAGE : APP_MODE_KEYBOARD;
    } else {
        // Power-on and an ordinary software/watchdog reboot always start as a
        // keyboard. This is the requested insertion default.
        selected = APP_MODE_KEYBOARD;
    }

    write_record(selected);
    clear_run_reset_latch();
    return selected;
}
