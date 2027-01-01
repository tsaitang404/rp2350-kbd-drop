#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include "flash_volume.h"
#include "typing_config.h"
#include "hardware/flash.h"
int interrupts_disabled;
unsigned erase_count;
unsigned program_count;
uint8_t fake_flash[KBD_FLASH_BYTES];
static uint8_t jedec[] = {0, 0xef, 0x40, 0x18};
void flash_do_cmd(const uint8_t *tx, uint8_t *rx, size_t count) {
    assert(interrupts_disabled && count == sizeof jedec && tx[0] == 0x9f);
    memcpy(rx, jedec, count);
}
void flash_range_erase(uint32_t offset, size_t count) {
    assert(interrupts_disabled);
    assert(offset >= KBD_STORAGE_OFFSET && offset + count <= KBD_STORAGE_OFFSET + KBD_STORAGE_BYTES);
    assert(offset % KBD_FLASH_SECTOR_SIZE == 0 && count % KBD_FLASH_SECTOR_SIZE == 0);
    ++erase_count;
    memset(fake_flash+offset,0xff,count);
}
void flash_range_program(uint32_t offset, const uint8_t *data, size_t count){
    assert(interrupts_disabled);
    assert(offset >= KBD_STORAGE_OFFSET && offset + count <= KBD_STORAGE_OFFSET + KBD_STORAGE_BYTES);
    assert(offset % KBD_FLASH_PAGE_SIZE == 0 && count % KBD_FLASH_PAGE_SIZE == 0);
    ++program_count;
    for(size_t i=0;i<count;i++) fake_flash[offset+i] &= data[i];
}
static bool emit(const uint8_t *bytes,size_t len,void *file) {
    return fwrite(bytes,1,len,file)==len;
}
int main(int argc,char **argv) {
    assert(argc==2 || argc==3 || argc==5);
    uint8_t *vol = fake_flash + KBD_STORAGE_OFFSET;
    if(argc==2){
        memset(fake_flash,0xff,sizeof fake_flash);
        // Reproduce an empty boot sector and 128 used sectors in the old
        // 1..4 MiB window using synthetic bytes only.
        uint8_t *old = fake_flash + 0x100000;
        memset(old + 4992u * KBD_BLOCK_SIZE, 0, 120u * KBD_BLOCK_SIZE);
        memset(old + 6120u * KBD_BLOCK_SIZE, 0x7e, 8u * KBD_BLOCK_SIZE);
        assert(KBD_CONFIG_OFFSET == 0xff000);
        if (KBD_VOLUME_MIB == 15) {
            assert(KBD_STORAGE_OFFSET == 0x100000 && KBD_STORAGE_BYTES == 0xf00000);
            assert(KBD_VOLUME_SECTORS == 30720 && KBD_SECTORS_PER_FAT == 120);
            assert(KBD_DATA_START_SECTOR == 257 && KBD_DATA_CLUSTERS == 30463);
        } else {
            assert(KBD_STORAGE_BYTES == 0x300000 && KBD_VOLUME_SECTORS == 6144);
            assert(KBD_SECTORS_PER_FAT == 24 && KBD_DATA_CLUSTERS == 6079);
        }
#if defined(KBD_FLASH_16M) && KBD_FLASH_16M
        assert(KBD_FLASH_BYTES == 0x1000000);
        assert(KBD_VOLUME_MIB == 15 || KBD_STORAGE_OFFSET == 0x400000);
        jedec[3] = 0x16;
        assert(!volume_flash_compatible() && !interrupts_disabled);
        jedec[3] = 0x18;
#else
        assert(KBD_STORAGE_OFFSET == 0x100000 && KBD_FLASH_BYTES == 0x400000);
#endif
        if (old == vol) {
            assert(!volume_init() && !erase_count && !program_count);
            memset(old, 0xff, KBD_STORAGE_BYTES);
        }
        static uint8_t snapshot[KBD_STORAGE_OFFSET];
        memcpy(snapshot, fake_flash, sizeof snapshot);
        assert(volume_flash_compatible() && !interrupts_disabled);
        vol[KBD_STORAGE_BYTES-1]=0x4d;
        assert(!volume_init() && !erase_count && !program_count);
        assert(vol[KBD_STORAGE_BYTES-1]==0x4d && vol[0]==0xff);
        vol[KBD_STORAGE_BYTES-1]=0xff;
        assert(volume_init() && !interrupts_disabled);
        assert(!volume_is_read_only() && volume_sector_count() == KBD_VOLUME_SECTORS);
        vol[19] ^= 1;
        assert(!volume_is_valid());
        vol[19] ^= 1;
        const uint32_t lba=KBD_DATA_START_SECTOR;
        uint8_t block[KBD_BLOCK_SIZE];
        memset(block,0x5a,sizeof block);
        assert(volume_write_sectors(lba,block,1));
        assert(erase_count==1 && !interrupts_disabled);
        assert(volume_write_sectors(lba,block,1));
        assert(erase_count==1 && !interrupts_disabled);
        assert(!volume_write_sectors(KBD_VOLUME_SECTORS,block,1));
        assert(!volume_write_sectors(KBD_VOLUME_SECTORS-1,block,2));
        assert(erase_count==1 && !interrupts_disabled);
        memset(block,0xff,sizeof block);
        assert(volume_write_sectors(lba,block,1));
        assert(erase_count==2 && !interrupts_disabled);
        const uint32_t last = KBD_VOLUME_SECTORS - 1u;
        uint8_t readback[KBD_BLOCK_SIZE];
        block[KBD_BLOCK_SIZE-1] = 0x6b;
        assert(volume_write_sectors(last, block, 1));
        assert(fake_flash[KBD_STORAGE_OFFSET + KBD_STORAGE_BYTES - 1u] == 0x6b);
        volume_read_sector(last, readback);
        assert(!memcmp(block, readback, sizeof block));
        assert(!volume_write_sectors(UINT32_MAX, block, 1));
        assert(!volume_write_sectors(last, block, UINT32_MAX));
        block[KBD_BLOCK_SIZE-1] = 0xff;
        assert(volume_write_sectors(last, block, 1));
        unsigned programs = program_count;
        assert(volume_init() && program_count == programs && erase_count == 4);
        assert(!memcmp(snapshot, fake_flash, sizeof snapshot));
        puts("First/last data sectors, geometry, reboot and reserved area passed");
        puts("Nonblank storage guard, bounds, unchanged writes and IRQ restoration passed");
        FILE *f = fopen(argv[1],"wb"); assert(f);
        assert(fwrite(vol,1,KBD_STORAGE_BYTES,f)==KBD_STORAGE_BYTES);
        assert(fclose(f)==0);
        printf("sectors=%u, data start=%u, sectors/cluster=%u, clusters=%u\n",KBD_VOLUME_SECTORS,KBD_DATA_START_SECTOR,KBD_SECTORS_PER_CLUSTER,(KBD_VOLUME_SECTORS-KBD_DATA_START_SECTOR)/KBD_SECTORS_PER_CLUSTER);
    } else {
        FILE *f=fopen(argv[1],"rb"); assert(f);
        memset(fake_flash, 0xff, sizeof fake_flash);
        assert(fseek(f, 0, SEEK_END) == 0);
        long length = ftell(f);
        rewind(f);
        bool legacy = KBD_VOLUME_MIB == 15 && length == 0x300000;
        assert(legacy || length == KBD_STORAGE_BYTES);
        if (legacy) {
            memset(vol + 4992u*KBD_BLOCK_SIZE, 0, 128u*KBD_BLOCK_SIZE);
            vol = fake_flash + KBD_EF4018_3M_OFFSET;
        }
        assert(fread(vol,1,(size_t)length,f)==(size_t)length);
        assert(fclose(f)==0);
        assert(volume_init() && volume_is_valid() && !program_count && !erase_count);
        assert(volume_sector_count() * KBD_BLOCK_SIZE == (uint32_t)length);
        assert(volume_is_read_only() == legacy);
        if (legacy) {
            uint8_t block[KBD_BLOCK_SIZE] = {0};
            assert(!volume_write_sectors(0,block,1));
            assert(!volume_write_sectors(6143,block,1));
            assert(!program_count && !erase_count);
            puts("Prior EF4018 3 MiB disk preserved read-only, no flash writes");
        }
        static volume_file_t files[KBD_MAX_FILES];
        size_t n=volume_list_files(files,KBD_MAX_FILES);
        printf("volume entries=%zu\n",n);
        if(n!=1) return 1;
        typing_config_t config = typing_config_load();
        if (argc == 5) {
            assert(!strcmp(files[0].name, "CONFIG.INI"));
            assert(config.speed == strtoul(argv[3], NULL, 10));
            assert(config.delay_ms == strtoul(argv[4], NULL, 10));
        } else {
            assert(config.speed == 400 && config.delay_ms == 3000);
        }
        printf("file=%s cluster=%u length=%u\n",files[0].name,files[0].first_cluster,files[0].size);
        FILE *out=fopen(argv[2],"wb"); assert(out);
        bool ok=volume_iterate_file(&files[0],emit,out);
        assert(fclose(out)==0);
        printf("volume_iterate_file returned %s\n",ok?"true":"false");
        return ok ? 0 : 1;
    }
    return 0;
}
