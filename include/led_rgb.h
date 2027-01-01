#ifndef KBD_LED_RGB_H
#define KBD_LED_RGB_H

#include <stdint.h>

void led_rgb_init(void);
void led_rgb_put(uint32_t grb);

#endif
