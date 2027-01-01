#ifndef FLASH_VOLUME_H
#define FLASH_VOLUME_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "kbd_config.h"

typedef struct {
    // FAT long names are UTF-16. 512 bytes is enough for normal UTF-8 names
    // and is deliberately larger than the HID keyboard can usually emit.
    char name[512];
    uint32_t first_cluster;
    uint32_t size;
    uint8_t attributes;
} volume_file_t;

typedef bool (*volume_bytes_cb_t)(const uint8_t *bytes, size_t length, void *context);

bool volume_flash_compatible(void);
bool volume_init(void);
bool volume_is_valid(void);
bool volume_is_read_only(void);
void volume_read_sector(uint32_t lba, uint8_t sector[KBD_BLOCK_SIZE]);
// A successful write has already been programmed and compared against flash.
bool volume_write_bytes(uint32_t lba, uint32_t offset, const uint8_t *data, uint32_t length);
bool volume_write_sectors(uint32_t lba, const uint8_t *data, uint32_t sector_count);
uint32_t volume_sector_count(void);

size_t volume_list_files(volume_file_t *files, size_t capacity);
// Explicit root lookup also sees hidden files, unlike the typing list.
bool volume_find_file(const char *name, volume_file_t *file);
bool volume_iterate_file(const volume_file_t *file, volume_bytes_cb_t callback, void *context);

#endif
