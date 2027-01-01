#include "flash_volume.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#include "hardware/flash.h"
#include "hardware/sync.h"
#include "hardware/regs/addressmap.h"
#include "pico/stdlib.h"

#if KBD_MSC_PIPELINE
#include "hardware/structs/scb.h"
#if !PICO_COPY_TO_RAM || PICO_NO_RAM_VECTOR_TABLE
#error "USB interrupts during flash operations require SRAM code and vectors"
#endif
#endif

static uint8_t flash_scratch[KBD_FLASH_SECTOR_SIZE] __attribute__((aligned(4)));
static uint8_t sector_buffer[KBD_BLOCK_SIZE];

typedef struct {
    uint32_t offset;
    uint32_t sectors;
    uint16_t fat_sectors;
} volume_layout_t;

static const volume_layout_t primary = {
    KBD_STORAGE_OFFSET, KBD_VOLUME_SECTORS, KBD_SECTORS_PER_FAT
};
#if KBD_VOLUME_MIB == 15
// A firmware update alone cannot move an occupied filesystem. Allow copies
// from the earlier EF4018 disk until a separately prepared 15 MiB image exists.
static const volume_layout_t previous = { KBD_EF4018_3M_OFFSET, 6144u, 24u };
#endif
static const volume_layout_t *active = &primary;

#ifdef PICO_FLASH_SIZE_BYTES
_Static_assert(KBD_STORAGE_OFFSET + KBD_STORAGE_BYTES <= PICO_FLASH_SIZE_BYTES,
               "The SDK flash driver must cover the whole volume");
#endif

bool volume_flash_compatible(void) {
#if defined(KBD_FLASH_16M) && KBD_FLASH_16M
    // On a smaller chip, high disk addresses can alias the firmware at zero.
    // Identify this board before touching either the mode record or the disk.
    uint8_t cmd[4] = {0x9f, 0, 0, 0};
    uint8_t id[4] = {0};
    const uint32_t irq_state = save_and_disable_interrupts();
    flash_do_cmd(cmd, id, sizeof(cmd));
    restore_interrupts(irq_state);
    return id[1] == 0xef && id[2] == 0x40 && id[3] == 0x18;
#else
    return true;
#endif
}

static inline uint16_t get_u16(const uint8_t *p) {
    return (uint16_t)p[0] | ((uint16_t)p[1] << 8);
}

static inline uint32_t get_u32(const uint8_t *p) {
    return (uint32_t)p[0] |
           ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) |
           ((uint32_t)p[3] << 24);
}

static inline void put_u16(uint8_t *p, uint16_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
}

static inline void put_u32(uint8_t *p, uint32_t value) {
    p[0] = (uint8_t)value;
    p[1] = (uint8_t)(value >> 8);
    p[2] = (uint8_t)(value >> 16);
    p[3] = (uint8_t)(value >> 24);
}

static const uint8_t *volume_flash_address(uint32_t lba) {
    return (const uint8_t *)(XIP_BASE + active->offset +
                             lba * KBD_BLOCK_SIZE);
}

uint32_t volume_sector_count(void) {
    return active->sectors;
}

bool volume_is_read_only(void) {
    return active != &primary;
}

static uint32_t root_start_sector(void) {
    return KBD_RESERVED_SECTORS + KBD_FAT_COUNT * active->fat_sectors;
}

void volume_read_sector(uint32_t lba, uint8_t sector[KBD_BLOCK_SIZE]) {
    if (lba >= volume_sector_count()) {
        memset(sector, 0, KBD_BLOCK_SIZE);
        return;
    }
    memcpy(sector, volume_flash_address(lba), KBD_BLOCK_SIZE);
}

#define PAGES_PER_ERASE (KBD_FLASH_SECTOR_SIZE / KBD_FLASH_PAGE_SIZE)
#define SECTORS_PER_ERASE (KBD_FLASH_SECTOR_SIZE / KBD_BLOCK_SIZE)
_Static_assert(KBD_FLASH_SECTOR_SIZE % KBD_BLOCK_SIZE == 0, "Whole logical sectors required");
_Static_assert(KBD_BLOCK_SIZE % KBD_FLASH_PAGE_SIZE == 0, "Whole flash pages required");

static bool all_erased(const uint8_t *data, size_t length) {
    // Callers check whole, aligned pages or sectors. memcpy avoids aliasing.
    for (size_t i = 0; i < length; i += sizeof(uint32_t)) {
        uint32_t word;
        memcpy(&word, data + i, sizeof word);
        if (word != UINT32_MAX) {
            return false;
        }
    }
    return true;
}

// Merge all bytes in this request that share a physical erase block. Never
// defer a partial block to a later USB request: power can disappear at any time.
static bool flash_update_block(uint32_t erase_offset, uint32_t within,
                               const uint8_t *data, uint32_t length) {
    const uint8_t *current = (const uint8_t *)(XIP_BASE + erase_offset);
    if (memcmp(current + within, data, length) == 0) {
        return true;
    }
    // A complete USB block already has a stable, aligned SRAM image. Only
    // assemble a separate copy for partial writes or non-SRAM callers.
    const uint8_t *image = data;
    bool direct = length == sizeof flash_scratch && ((uintptr_t)data & 3u) == 0;
#if PICO_ON_DEVICE
    direct = direct && (uintptr_t)data >= SRAM_BASE &&
             (uintptr_t)data <= SRAM_END - sizeof flash_scratch;
#endif
    if (!direct) {
        memcpy(flash_scratch, current, sizeof flash_scratch);
        memcpy(flash_scratch + within, data, length);
        image = flash_scratch;
    }

    // Directly program blank pages only. Do not assume a flash chip supports
    // programming the same page multiple times between erases.
    bool program[PAGES_PER_ERASE];
    bool erase = false;
    for (uint32_t i = 0; i < PAGES_PER_ERASE; ++i) {
        const uint32_t pos = i * KBD_FLASH_PAGE_SIZE;
        program[i] = memcmp(current + pos, image + pos, KBD_FLASH_PAGE_SIZE) != 0;
        if (program[i] && !all_erased(current + pos, KBD_FLASH_PAGE_SIZE)) {
            erase = true;
            break;
        }
    }
    if (erase) {
        // Restore every nonblank page, including neighbours outside the write.
        for (uint32_t i = 0; i < PAGES_PER_ERASE; ++i) {
            program[i] = !all_erased(image + i * KBD_FLASH_PAGE_SIZE,
                                     KBD_FLASH_PAGE_SIZE);
        }
    }

    // Single core. The pipeline build places the IRQ code and constants in
    // SRAM. Fall back to masking IRQs if the RAM vector table isn't active.
#if KBD_MSC_PIPELINE
    const bool mask_irqs = scb_hw->vtor < SRAM_BASE || scb_hw->vtor >= SRAM_END;
#else
    const bool mask_irqs = true;
#endif
    const uint32_t irq_state = mask_irqs ? save_and_disable_interrupts() : 0;
    if (erase) {
        flash_range_erase(erase_offset, KBD_FLASH_SECTOR_SIZE);
    }
    for (uint32_t i = 0; i < PAGES_PER_ERASE;) {
        if (!program[i]) {
            ++i;
            continue;
        }
        const uint32_t first = i;
        do {
            ++i;
        } while (i < PAGES_PER_ERASE && program[i]);
        const uint32_t pos = first * KBD_FLASH_PAGE_SIZE;
        flash_range_program(erase_offset + pos, image + pos,
                            (i - first) * KBD_FLASH_PAGE_SIZE);
    }
    if (mask_irqs) {
        restore_interrupts(irq_state);
    }
    return memcmp(current, image, sizeof flash_scratch) == 0;
}

bool volume_write_bytes(uint32_t lba, uint32_t offset, const uint8_t *data, uint32_t length) {
    // Reject the whole request before changing the first block.
    if (volume_is_read_only() || lba >= KBD_VOLUME_SECTORS || offset >= KBD_BLOCK_SIZE ||
        length > (KBD_VOLUME_SECTORS - lba) * KBD_BLOCK_SIZE - offset || (length && !data)) {
        return false;
    }
    uint32_t address = KBD_STORAGE_OFFSET + lba * KBD_BLOCK_SIZE + offset;
    while (length) {
        const uint32_t within = address % KBD_FLASH_SECTOR_SIZE;
        const uint32_t room = KBD_FLASH_SECTOR_SIZE - within;
        const uint32_t chunk = length < room ? length : room;
        if (!flash_update_block(address - within, within, data, chunk)) {
            return false;
        }
        address += chunk;
        data += chunk;
        length -= chunk;
    }
    return true;
}

bool volume_write_sectors(uint32_t lba, const uint8_t *data, uint32_t sector_count) {
    return sector_count <= KBD_VOLUME_SECTORS &&
           volume_write_bytes(lba, 0, data, sector_count * KBD_BLOCK_SIZE);
}

static bool sector_is_erased(uint32_t lba) {
    return all_erased(volume_flash_address(lba), KBD_BLOCK_SIZE);
}

bool volume_is_valid(void) {
    uint8_t boot[KBD_BLOCK_SIZE];
    volume_read_sector(0, boot);
    return get_u16(boot + 11) == KBD_BLOCK_SIZE &&
           boot[13] == KBD_SECTORS_PER_CLUSTER &&
           get_u16(boot + 14) == KBD_RESERVED_SECTORS &&
           boot[16] == KBD_FAT_COUNT &&
           get_u16(boot + 17) == KBD_ROOT_ENTRIES &&
           get_u16(boot + 19) == active->sectors &&
           get_u16(boot + 22) == active->fat_sectors &&
           get_u32(boot + 32) == 0 &&
           get_u16(boot + 510) == 0xaa55;
}

static void make_boot_sector(uint8_t *sector) {
    memset(sector, 0, KBD_BLOCK_SIZE);
    sector[0] = 0xeb;
    sector[1] = 0x3c;
    sector[2] = 0x90;
    memcpy(sector + 3, "MSDOS5.0", 8);
    put_u16(sector + 11, KBD_BLOCK_SIZE);
    sector[13] = KBD_SECTORS_PER_CLUSTER;
    put_u16(sector + 14, KBD_RESERVED_SECTORS);
    sector[16] = KBD_FAT_COUNT;
    put_u16(sector + 17, KBD_ROOT_ENTRIES);
    put_u16(sector + 19, KBD_VOLUME_SECTORS);
    sector[21] = 0xf8;
    put_u16(sector + 22, KBD_SECTORS_PER_FAT);
    put_u16(sector + 24, 1);
    put_u16(sector + 26, 1);
    put_u32(sector + 28, 0);
    put_u32(sector + 32, 0);
    sector[36] = 0x80;
    sector[38] = 0x29;
    put_u32(sector + 39, 0x23504b44u);
    memcpy(sector + 43, KBD_VOLUME_LABEL, 11);
    memcpy(sector + 54, "FAT16   ", 8);
    put_u16(sector + 510, 0xaa55);
}

static void make_fat_sector(uint8_t *sector) {
    memset(sector, 0, KBD_BLOCK_SIZE);
    put_u16(sector, 0xfff8);
    put_u16(sector + 2, 0xffff);
}

static bool format_volume(void) {
    // volume_init has already checked every sector for erased flash.
    const uint32_t blocks = (KBD_DATA_START_SECTOR + SECTORS_PER_ERASE - 1u) / SECTORS_PER_ERASE;
    // Publish the boot sector last, after both FATs and the root directory.
    for (uint32_t block = blocks; block-- > 0;) {
        memset(flash_scratch, 0, sizeof(flash_scratch));
        const uint32_t first_lba = block * SECTORS_PER_ERASE;
        // Leave data clusters erased when the root directory ends mid-block.
        const uint32_t remaining = KBD_DATA_START_SECTOR - first_lba;
        const uint32_t count = remaining < SECTORS_PER_ERASE ? remaining : SECTORS_PER_ERASE;

        for (uint32_t i = 0; i < count; ++i) {
            const uint32_t lba = first_lba + i;
            uint8_t *sector = flash_scratch + i * KBD_BLOCK_SIZE;
            if (lba == 0) {
                make_boot_sector(sector);
            } else if (lba >= KBD_RESERVED_SECTORS &&
                       lba < KBD_RESERVED_SECTORS + KBD_FAT_COUNT * KBD_SECTORS_PER_FAT &&
                       ((lba - KBD_RESERVED_SECTORS) % KBD_SECTORS_PER_FAT) == 0) {
                make_fat_sector(sector);
            } else if (lba == KBD_DATA_START_SECTOR - KBD_ROOT_SECTORS) {
                // Match the root directory volume label to the boot sector.
                memcpy(sector, KBD_VOLUME_LABEL, 11);
                sector[11] = 0x08;
            }
        }

        const uint32_t irq_state = save_and_disable_interrupts();
        flash_range_program(KBD_STORAGE_OFFSET + first_lba * KBD_BLOCK_SIZE,
                            flash_scratch, count * KBD_BLOCK_SIZE);
        restore_interrupts(irq_state);
        if (memcmp(volume_flash_address(first_lba), flash_scratch, count * KBD_BLOCK_SIZE) != 0) {
            return false;
        }
    }
    return volume_is_valid();
}

bool volume_init(void) {
    active = &primary;
    if (volume_is_valid()) {
        return true;
    }

#if KBD_VOLUME_MIB == 15
    if (sector_is_erased(0)) {
        active = &previous;
        const uint8_t *boot = volume_flash_address(0);
        if (volume_is_valid() && get_u32(boot + 39) == 0x23504b44u &&
            memcmp(boot + 54, "FAT16   ", 8) == 0) {
            return true;
        }
        active = &primary;
    }
#endif

    // Only auto-format a genuinely erased volume. A non-erased invalid volume
    // is reported as an error so a damaged user's files are not silently lost.
    for (uint32_t lba = 0; lba < KBD_VOLUME_SECTORS; ++lba) {
        if (!sector_is_erased(lba)) {
            return false;
        }
    }
    return format_volume();
}

static void reset_lfn(uint16_t lfn[260], bool *active) {
    for (size_t i = 0; i < 260; ++i) {
        lfn[i] = 0xffff;
    }
    *active = false;
}

static void copy_lfn_piece(uint16_t lfn[260], const uint8_t *entry) {
    const uint8_t sequence = entry[0] & 0x1f;
    if (sequence == 0 || sequence > 20) {
        return;
    }
    const size_t base = (sequence - 1u) * 13u;
    const uint8_t offsets[] = {1, 3, 5, 7, 9, 14, 16, 18, 20, 22, 24, 28, 30};
    for (size_t i = 0; i < 13; ++i) {
        lfn[base + i] = get_u16(entry + offsets[i]);
    }
}

static size_t utf16_to_utf8(const uint16_t *input, char *output, size_t capacity) {
    size_t out = 0;
    for (size_t i = 0; i < 260 && out + 1 < capacity; ++i) {
        uint32_t codepoint = input[i];
        if (codepoint == 0 || codepoint == 0xffff) {
            break;
        }
        if (codepoint >= 0xd800 && codepoint <= 0xdbff && i + 1 < 260) {
            const uint32_t low = input[i + 1];
            if (low >= 0xdc00 && low <= 0xdfff) {
                codepoint = 0x10000u + ((codepoint - 0xd800u) << 10) +
                            (low - 0xdc00u);
                ++i;
            }
        }

        if (codepoint < 0x80 && out + 1 < capacity) {
            output[out++] = (char)codepoint;
        } else if (codepoint < 0x800 && out + 2 < capacity) {
            output[out++] = (char)(0xc0 | (codepoint >> 6));
            output[out++] = (char)(0x80 | (codepoint & 0x3f));
        } else if (codepoint < 0x10000 && out + 3 < capacity) {
            output[out++] = (char)(0xe0 | (codepoint >> 12));
            output[out++] = (char)(0x80 | ((codepoint >> 6) & 0x3f));
            output[out++] = (char)(0x80 | (codepoint & 0x3f));
        } else if (out + 4 < capacity) {
            output[out++] = (char)(0xf0 | (codepoint >> 18));
            output[out++] = (char)(0x80 | ((codepoint >> 12) & 0x3f));
            output[out++] = (char)(0x80 | ((codepoint >> 6) & 0x3f));
            output[out++] = (char)(0x80 | (codepoint & 0x3f));
        }
    }
    output[out] = '\0';
    return out;
}

static void short_name_to_utf8(const uint8_t *entry, char output[512]) {
    size_t out = 0;
    for (size_t i = 0; i < 8 && entry[i] != ' '; ++i) {
        output[out++] = (char)entry[i];
    }
    if (entry[8] != ' ') {
        output[out++] = '.';
        for (size_t i = 8; i < 11 && entry[i] != ' '; ++i) {
            output[out++] = (char)entry[i];
        }
    }
    output[out] = '\0';
}

static int file_compare(const void *a, const void *b) {
    const volume_file_t *left = (const volume_file_t *)a;
    const volume_file_t *right = (const volume_file_t *)b;
    return strcmp(left->name, right->name);
}

static size_t scan_root(volume_file_t *files, size_t capacity, const char *lookup) {
    if (!files || capacity == 0 || !volume_is_valid()) {
        return 0;
    }

    size_t count = 0;
    uint16_t lfn[260];
    bool lfn_active;
    reset_lfn(lfn, &lfn_active);

    const uint32_t root_start = root_start_sector();
    bool stop = false;

    for (uint32_t sector_index = 0;
         sector_index < KBD_ROOT_SECTORS && !stop;
         ++sector_index) {
        volume_read_sector(root_start + sector_index, sector_buffer);
        for (uint32_t entry_index = 0; entry_index < KBD_BLOCK_SIZE / 32u; ++entry_index) {
            const uint8_t *entry = sector_buffer + entry_index * 32u;
            if (entry[0] == 0x00) {
                stop = true;
                break;
            }
            if (entry[0] == 0xe5) {
                reset_lfn(lfn, &lfn_active);
                continue;
            }
            if (entry[11] == 0x0f) {
                copy_lfn_piece(lfn, entry);
                lfn_active = true;
                continue;
            }

            if ((entry[11] & 0x18) != 0 || (!lookup && (entry[11] & 0x06))) {
                reset_lfn(lfn, &lfn_active);
                continue;
            }
            if (count >= capacity) {
                reset_lfn(lfn, &lfn_active);
                continue;
            }

            volume_file_t *file = &files[count];
            memset(file, 0, sizeof(*file));
            if (lfn_active) {
                utf16_to_utf8(lfn, file->name, sizeof(file->name));
            }
            if (file->name[0] == '\0') {
                short_name_to_utf8(entry, file->name);
            }
            file->attributes = entry[11];
            file->first_cluster = get_u16(entry + 26);
            file->size = get_u32(entry + 28);
            reset_lfn(lfn, &lfn_active);
            if (lookup) {
                if (strcasecmp(file->name, lookup) == 0) return 1;
            } else if (file->name[0] != '.') {
                // A leading dot does not necessarily set the FAT hidden bit.
                ++count;
            }
        }
    }

    qsort(files, count, sizeof(files[0]), file_compare);
    return count;
}

size_t volume_list_files(volume_file_t *files, size_t capacity) {
    return scan_root(files, capacity, NULL);
}

bool volume_find_file(const char *name, volume_file_t *file) {
    return name && scan_root(file, 1, name) == 1;
}

static uint16_t fat16_next_cluster(uint16_t cluster) {
    const uint32_t fat_byte = (uint32_t)cluster * 2u;
    const uint32_t lba = KBD_RESERVED_SECTORS + fat_byte / KBD_BLOCK_SIZE;
    const uint32_t offset = fat_byte % KBD_BLOCK_SIZE;
    volume_read_sector(lba, sector_buffer);
    return get_u16(sector_buffer + offset);
}

bool volume_iterate_file(const volume_file_t *file, volume_bytes_cb_t callback, void *context) {
    if (!file || !callback) {
        return false;
    }
    if (file->size == 0) {
        return true;
    }
    if (file->first_cluster < 2) {
        return false;
    }

    uint32_t remaining = file->size;
    uint16_t cluster = (uint16_t)file->first_cluster;
    const uint32_t data_start = root_start_sector() + KBD_ROOT_SECTORS;
    const uint32_t clusters = (volume_sector_count() - data_start) / KBD_SECTORS_PER_CLUSTER;
    uint8_t data_sector[KBD_BLOCK_SIZE];

    if (file->first_cluster >= clusters + 2u ||
        remaining > clusters * KBD_SECTORS_PER_CLUSTER * KBD_BLOCK_SIZE) {
        return false;
    }
    while (remaining != 0) {
        if (cluster < 2 || cluster >= clusters + 2u) {
            return false;
        }
        const uint32_t cluster_index = (uint32_t)cluster - 2u;
        const uint32_t first_lba = data_start +
                                   cluster_index * KBD_SECTORS_PER_CLUSTER;
        for (uint32_t i = 0; i < KBD_SECTORS_PER_CLUSTER && remaining != 0; ++i) {
            volume_read_sector(first_lba + i, data_sector);
            const size_t length = remaining < KBD_BLOCK_SIZE ? remaining : KBD_BLOCK_SIZE;
            if (!callback(data_sector, length, context)) {
                return false;
            }
            remaining -= (uint32_t)length;
        }
        if (remaining != 0) {
            cluster = fat16_next_cluster(cluster);
        }
    }
    return true;
}
