#ifndef APP_MODE_H
#define APP_MODE_H

#include <stdbool.h>

typedef enum {
    APP_MODE_KEYBOARD = 0,
    APP_MODE_STORAGE = 1,
} app_mode_t;

app_mode_t mode_manager_boot(void);
bool mode_manager_is_run_reset(void);

#endif
