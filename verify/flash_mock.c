#include "flash_mock.h"

#include <assert.h>
#include <string.h>

#include "hardware/flash.h"

uint8_t fake_flash[KBD_FLASH_BYTES];
uint8_t jedec[] = {0, 0xef, 0x40, 0x18};
int interrupts_disabled;
unsigned erase_count;
unsigned program_count;
unsigned programmed_bytes;
bool drop_next_program;

void flash_do_cmd(const uint8_t *tx, uint8_t *rx, size_t count) {
    assert(interrupts_disabled && count == sizeof jedec && tx[0] == 0x9f);
    memcpy(rx, jedec, count);
}

void flash_range_erase(uint32_t offset, size_t count) {
    assert(interrupts_disabled);
    assert(offset >= KBD_STORAGE_OFFSET && offset + count <= KBD_STORAGE_OFFSET + KBD_STORAGE_BYTES);
    assert(offset % KBD_FLASH_SECTOR_SIZE == 0 && count == KBD_FLASH_SECTOR_SIZE);
    ++erase_count;
    memset(fake_flash + offset, 0xff, count);
}

void flash_range_program(uint32_t offset, const uint8_t *data, size_t count) {
    assert(interrupts_disabled);
    assert(offset >= KBD_STORAGE_OFFSET && offset + count <= KBD_STORAGE_OFFSET + KBD_STORAGE_BYTES);
    assert(offset % KBD_FLASH_PAGE_SIZE == 0 && count && count % KBD_FLASH_PAGE_SIZE == 0);
    assert(offset % KBD_FLASH_SECTOR_SIZE + count <= KBD_FLASH_SECTOR_SIZE);
    ++program_count;
    programmed_bytes += count;
    if (drop_next_program) {
        drop_next_program = false;
        return;
    }
    for (size_t i = 0; i < count; ++i) {
        assert(fake_flash[offset + i] == 0xff);
        fake_flash[offset + i] = data[i];
    }
}
