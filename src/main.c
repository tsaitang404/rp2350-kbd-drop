#include "app_mode.h"
#include "file_output.h"
#include "flash_volume.h"
#include "keyboard.h"
#include "led_status.h"
#include "typing_config.h"
#include "usb_descriptors.h"
#include "usb_storage.h"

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
    const bool storage_ready = usb_storage_init();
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
            const bool success = storage_ready && file_output_all(&config);
            led_status_set(success ? LED_STATE_DONE : LED_STATE_ERROR);
        }
    }
}
