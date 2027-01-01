#ifndef TYPING_CONFIG_H
#define TYPING_CONFIG_H

#include "kbd_config.h"

typedef struct {
    uint32_t speed;
    uint32_t delay_ms;
} typing_config_t;

#define TYPING_CONFIG_DEFAULTS { KBD_DEFAULT_SPEED, KBD_DEFAULT_DELAY_MS }

typing_config_t typing_config_load(void);

#endif
