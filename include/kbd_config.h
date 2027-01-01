#ifndef KBD_CONFIG_H
#define KBD_CONFIG_H

#include <stdint.h>

#ifndef KBD_VOLUME_MIB
#define KBD_VOLUME_MIB           3
#endif

#define KBD_EF4018_3M_OFFSET     0x400000u
#if defined(KBD_FLASH_16M) && KBD_FLASH_16M
#define KBD_FLASH_BYTES          0x1000000u
#define KBD_STORAGE_OFFSET       ((KBD_VOLUME_MIB == 15) ? 0x100000u : KBD_EF4018_3M_OFFSET)
#else
#define KBD_FLASH_BYTES          0x400000u
#define KBD_STORAGE_OFFSET       0x100000u
#endif
#define KBD_STORAGE_BYTES        (KBD_VOLUME_MIB * 1024u * 1024u)

#if KBD_VOLUME_MIB != 3 && KBD_VOLUME_MIB != 15
#error "Unsupported FAT16 volume size"
#endif
#if KBD_STORAGE_OFFSET + KBD_STORAGE_BYTES > KBD_FLASH_BYTES
#error "The configured storage region does not fit in the flash size"
#endif

#define KBD_BLOCK_SIZE           512u
#define KBD_FLASH_SECTOR_SIZE   4096u
#define KBD_FLASH_PAGE_SIZE     256u
#if KBD_STORAGE_OFFSET % KBD_FLASH_SECTOR_SIZE || KBD_STORAGE_BYTES % KBD_FLASH_SECTOR_SIZE
#error "The MSC volume must use whole flash erase sectors"
#endif

#define KBD_VOLUME_SECTORS      (KBD_STORAGE_BYTES / KBD_BLOCK_SIZE)
#define KBD_RESERVED_SECTORS    1u
#define KBD_FAT_COUNT           2u
#define KBD_ROOT_ENTRIES        256u
#define KBD_ROOT_SECTORS        ((KBD_ROOT_ENTRIES * 32u) / KBD_BLOCK_SIZE)
// With one sector per cluster, a sector of FAT16 holds 256 entries.
// Sizing for the entire volume also leaves room for reserved entries 0, 1.
#define KBD_FAT_SECTORS_FOR(n)  (((n) + (KBD_BLOCK_SIZE / 2u) - 1u) / (KBD_BLOCK_SIZE / 2u))
#define KBD_SECTORS_PER_FAT     KBD_FAT_SECTORS_FOR(KBD_VOLUME_SECTORS)
#define KBD_SECTORS_PER_CLUSTER 1u
#define KBD_DATA_START_SECTOR   (KBD_RESERVED_SECTORS + \
                                 KBD_FAT_COUNT * KBD_SECTORS_PER_FAT + \
                                 KBD_ROOT_SECTORS)
#define KBD_DATA_CLUSTERS       ((KBD_VOLUME_SECTORS - KBD_DATA_START_SECTOR) / KBD_SECTORS_PER_CLUSTER)
#if KBD_DATA_CLUSTERS < 4085u || KBD_DATA_CLUSTERS >= 65525u
#error "Storage geometry must describe a FAT16 volume"
#endif
#if (KBD_DATA_CLUSTERS + 2u) * 2u > KBD_SECTORS_PER_FAT * KBD_BLOCK_SIZE
#error "FAT16 table cannot describe all data clusters"
#endif
#define KBD_MAX_FILES           KBD_ROOT_ENTRIES

#define KBD_CONFIG_SECTOR_SIZE  KBD_FLASH_SECTOR_SIZE
// The mode record belongs to the firmware. Never move it into the old disk.
#define KBD_CONFIG_OFFSET       (0x100000u - KBD_CONFIG_SECTOR_SIZE)
#define KBD_CONFIG_MAGIC        0x4B424D31u /* KBM1 */

#if KBD_CONFIG_OFFSET + KBD_CONFIG_SECTOR_SIZE > KBD_STORAGE_OFFSET
#error "The mode record sector overlaps the MSC storage region"
#endif

#define KBD_HID_REPORT_ID       0u
#define KBD_DEFAULT_SPEED       400u
#define KBD_MAX_SPEED           500u
#define KBD_DEFAULT_DELAY_MS    3000u
#define KBD_DEFAULT_BASE64_LINE_LENGTH   256u
#define KBD_DEFAULT_BASE64_LINE_DELAY_MS 20u

#define KBD_VOLUME_LABEL        "KBD-DROP   "

#endif
