#ifndef APP_MODE_H
#define APP_MODE_H

#include <stdbool.h>
#include <stdint.h>

#ifndef KBD_AUTO_SWITCH
#define KBD_AUTO_SWITCH 0
#endif

typedef enum {
    APP_MODE_KEYBOARD = 0,
    APP_MODE_STORAGE = 1,
} app_mode_t;

#if KBD_AUTO_SWITCH
app_mode_t auto_mode_boot(bool power_on);
void auto_mode_usb_reset(void);
bool auto_mode_should_send(bool ready, uint64_t now_us, uint32_t delay_ms);
#else
app_mode_t mode_manager_boot(void);
bool mode_manager_is_run_reset(void);
#endif

#endif
