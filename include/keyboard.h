#ifndef KBD_KEYBOARD_H
#define KBD_KEYBOARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

void keyboard_init(uint32_t speed);
bool keyboard_send_ascii(const uint8_t *bytes, size_t length);
bool keyboard_send_ascii_byte(uint8_t byte);
bool keyboard_send_filename(const char *name);
bool keyboard_pause_ms(uint32_t ms);
void keyboard_service(void);

#endif
