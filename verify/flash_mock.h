#ifndef VERIFY_FLASH_MOCK_H
#define VERIFY_FLASH_MOCK_H

#include <stdbool.h>
#include <stdint.h>

#include "kbd_config.h"

extern uint8_t fake_flash[KBD_FLASH_BYTES];
extern uint8_t jedec[4];
extern int interrupts_disabled;
extern unsigned erase_count;
extern unsigned program_count;
extern unsigned programmed_bytes;
extern bool drop_next_program;

#endif
