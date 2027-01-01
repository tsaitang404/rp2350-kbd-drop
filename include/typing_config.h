#ifndef TYPING_CONFIG_H
#define TYPING_CONFIG_H

#include "kbd_config.h"

typedef struct {
    uint32_t speed;
    uint32_t delay_ms;
    uint32_t base64_line_length;
    uint32_t base64_line_delay_ms;
} typing_config_t;

#define TYPING_CONFIG_DEFAULTS {                                     \
    .speed = KBD_DEFAULT_SPEED,                                      \
    .delay_ms = KBD_DEFAULT_DELAY_MS,                                \
    .base64_line_length = KBD_DEFAULT_BASE64_LINE_LENGTH,             \
    .base64_line_delay_ms = KBD_DEFAULT_BASE64_LINE_DELAY_MS,         \
}

typing_config_t typing_config_load(void);

#endif
