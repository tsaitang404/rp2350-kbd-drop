#ifndef KBD_KEYBOARD_H
#define KBD_KEYBOARD_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

bool keyboard_init(void);
bool keyboard_send_ascii(const uint8_t *bytes, size_t length);
bool keyboard_send_ascii_byte(uint8_t byte);
bool keyboard_send_filename(const char *name);
void keyboard_service(void);

#endif
