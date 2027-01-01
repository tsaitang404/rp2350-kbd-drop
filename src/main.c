#include <string.h>

#include "app_mode.h"
#include "file_output.h"
#include "flash_volume.h"
#include "keyboard.h"
#include "led_status.h"
#include "typing_config.h"
#include "usb_descriptors.h"

#if KBD_AUTO_SWITCH
#include "hardware/regs/powman.h"
#include "hardware/structs/powman.h"
#else
#include "hardware/gpio.h"
#include "hardware/regs/io_qspi.h"
#include "hardware/sync.h"
#include "hardware/structs/ioqspi.h"
#include "hardware/structs/sio.h"
#endif
#include "pico/bootrom.h"
#include "pico/stdlib.h"
#include "bsp/board_api.h"
#include "tusb.h"

static bool storage_ready;

#if !KBD_AUTO_SWITCH
// BOOTSEL is connected to the QSPI chip-select pin, not to an ordinary GPIO.
// This routine follows the official Pico board technique: run from SRAM while
// briefly floating QSPI CS and sample the high GPIO input.
static bool __no_inline_not_in_flash_func(bootsel_pressed)(void) {
    const uint32_t interrupts = save_and_disable_interrupts();

    hw_write_masked(&ioqspi_hw->io[1].ctrl,
                    GPIO_OVERRIDE_LOW << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    for (volatile int i = 0; i < 1000; ++i) {
        __asm volatile("nop");
    }

#if defined(PICO_RP2040)
    const uint32_t cs_bit = 1u << 1;
#else
    const uint32_t cs_bit = SIO_GPIO_HI_IN_QSPI_CSN_BITS;
#endif
    const bool pressed = (sio_hw->gpio_hi_in & cs_bit) == 0;

    hw_write_masked(&ioqspi_hw->io[1].ctrl,
                    GPIO_OVERRIDE_NORMAL << IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_LSB,
                    IO_QSPI_GPIO_QSPI_SS_CTRL_OEOVER_BITS);
    restore_interrupts(interrupts);
    return pressed;
}
#endif

static void storage_msc_read_bytes(uint32_t lba, uint32_t offset,
                                   void *buffer, uint32_t length) {
    uint8_t *destination = (uint8_t *)buffer;
    while (length != 0) {
        uint8_t sector[KBD_BLOCK_SIZE];
        volume_read_sector(lba, sector);
        const uint32_t available = KBD_BLOCK_SIZE - offset;
        const uint32_t amount = length < available ? length : available;
        memcpy(destination, sector + offset, amount);
        destination += amount;
        length -= amount;
        ++lba;
        offset = 0;
    }
}

static bool storage_msc_write_bytes(uint32_t lba, uint32_t offset,
                                    const uint8_t *buffer, uint32_t length) {
    while (length != 0) {
        uint8_t sector[KBD_BLOCK_SIZE];
        volume_read_sector(lba, sector);
        const uint32_t available = KBD_BLOCK_SIZE - offset;
        const uint32_t amount = length < available ? length : available;
        memcpy(sector + offset, buffer, amount);
        if (!volume_write_sectors(lba, sector, 1)) {
            return false;
        }
        buffer += amount;
        length -= amount;
        ++lba;
        offset = 0;
    }
    return true;
}

// TinyUSB MSC callbacks.
uint8_t tud_msc_get_maxlun_cb(void) {
    // TinyUSB subtracts one when it builds the GET_MAX_LUN response.
    return 1;
}

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8],
                        uint8_t product_id[16], uint8_t product_rev[4]) {
    (void)lun;
    memset(vendor_id, ' ', 8);
    memset(product_id, ' ', 16);
    memset(product_rev, ' ', 4);
    memcpy(vendor_id, "RP2350", 6);
    memcpy(product_id, "KBD DROP", 8);
    memcpy(product_rev, "1.0", 3);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
    (void)lun;
    return storage_ready;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t *block_count, uint16_t *block_size) {
    (void)lun;
    *block_count = volume_sector_count();
    *block_size = KBD_BLOCK_SIZE;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition,
                           bool start, bool load_eject) {
    (void)lun;
    (void)power_condition;
    (void)start;
    (void)load_eject;
    return storage_ready;
}

bool tud_msc_prevent_allow_medium_removal_cb(uint8_t lun,
                                             uint8_t prohibit_removal,
                                             uint8_t control) {
    (void)lun;
    (void)prohibit_removal;
    (void)control;
    return true;
}

bool tud_msc_is_writable_cb(uint8_t lun) {
    (void)lun;
    return storage_ready && !volume_is_read_only();
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                          void *buffer, uint32_t bufsize) {
    (void)lun;
    if (!storage_ready || lba >= volume_sector_count() ||
        offset >= KBD_BLOCK_SIZE ||
        (uint64_t)lba * KBD_BLOCK_SIZE + offset + bufsize >
            (uint64_t)volume_sector_count() * KBD_BLOCK_SIZE) {
        return -1;
    }
    storage_msc_read_bytes(lba, offset, buffer, bufsize);
    return (int32_t)bufsize;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                           uint8_t *buffer, uint32_t bufsize) {
    if (!tud_msc_is_writable_cb(lun) || lba >= volume_sector_count() ||
        offset >= KBD_BLOCK_SIZE ||
        (uint64_t)lba * KBD_BLOCK_SIZE + offset + bufsize >
            (uint64_t)volume_sector_count() * KBD_BLOCK_SIZE) {
        return -1;
    }
    if (!bufsize) {
        return 0;
    }
    led_status_storage_write();
    if (!storage_msc_write_bytes(lba, offset, buffer, bufsize)) {
        led_status_set(LED_STATE_ERROR);
        return -1;
    }
    led_status_storage_write();
    return (int32_t)bufsize;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16],
                        void *buffer, uint16_t bufsize) {
    (void)buffer;
    (void)bufsize;
    tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
    (void)scsi_cmd;
    return -1;
}

#if KBD_AUTO_SWITCH
// TinyUSB can deliver a suspend and resume in one task call. Restart the
// countdown even if the main loop never observed the endpoint going away.
void tud_mount_cb(void) { auto_mode_usb_reset(); }
void tud_umount_cb(void) { auto_mode_usb_reset(); }
void tud_suspend_cb(bool remote_wakeup_en) {
    (void)remote_wakeup_en;
    auto_mode_usb_reset();
}
#endif

int main(void) {
#ifndef KBD_WS2812_PIN
    // With the pico2 BSP and native USB, board_init only sets up the
    // monochrome LED on GP25. Leave that pin untouched on RGB boards.
    board_init();
#endif
    if (!volume_flash_compatible()) {
        reset_usb_boot(0, 0);
    }
    storage_ready = volume_init();
#if KBD_AUTO_SWITCH
    const bool power_on = (powman_hw->chip_reset & POWMAN_CHIP_RESET_HAD_POR_BITS) != 0;
    const app_mode_t current_mode = auto_mode_boot(storage_ready && power_on);
#else
    const app_mode_t current_mode = mode_manager_boot();
    bool last_bootsel = false;
#endif
    usb_descriptors_set_mode(current_mode);
    led_status_init();
    if (!storage_ready) {
        led_status_set(LED_STATE_ERROR);
    } else {
        led_status_set(current_mode == APP_MODE_STORAGE
                           ? LED_STATE_STORAGE
                           : LED_STATE_KEYBOARD);
    }
    typing_config_t config = TYPING_CONFIG_DEFAULTS;
    if (storage_ready && current_mode == APP_MODE_KEYBOARD) {
        config = typing_config_load();
    }
    keyboard_init(config.speed);

    tud_init(0);

    while (true) {
        tud_task_ext(0, false);
        led_status_task();

#if KBD_AUTO_SWITCH
        const bool ready = storage_ready && tud_ready() &&
                           (current_mode == APP_MODE_STORAGE || tud_hid_ready());
        const bool send = auto_mode_should_send(ready, time_us_64(), config.delay_ms);
#else
        const bool boot_now = current_mode == APP_MODE_KEYBOARD && bootsel_pressed();
        const bool send = boot_now && !last_bootsel;
        last_bootsel = boot_now;
#endif
        if (send) {
            led_status_set(LED_STATE_SENDING);
            const bool success = storage_ready && file_output_all();
            led_status_set(success ? LED_STATE_DONE : LED_STATE_ERROR);
        }
    }
}
