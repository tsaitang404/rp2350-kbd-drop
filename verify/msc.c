#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "class/msc/msc_device.h"
#include "flash_mock.h"
#include "flash_volume.h"
#include "led_status.h"
#include "usb_storage.h"

_Static_assert(CFG_TUD_MSC_EP_BUFSIZE == KBD_FLASH_SECTOR_SIZE, "Transfer a full erase block");
_Static_assert(KBD_BLOCK_SIZE == 512, "Preserve the FAT16 logical block size");

static unsigned write_events, error_events;
static uint8_t sense;

void led_status_storage_write(void) { ++write_events; }

void led_status_set(led_state_t state) {
    assert(state == LED_STATE_ERROR);
    ++error_events;
}

bool tud_msc_set_sense(uint8_t lun, uint8_t key, uint8_t code, uint8_t qualifier) {
    (void)code;
    assert(lun == 0 && qualifier == 0);
    sense = key;
    return true;
}

static void test_bounds(uint32_t last) {
    uint8_t buf[512] = {0};
    const unsigned programs = program_count, erases = erase_count, events = write_events;
    assert(tud_msc_write10_cb(0, last, 0, NULL, 0) == 0);
    assert(tud_msc_write10_cb(0, last, 0, NULL, 1) < 0);
    assert(tud_msc_write10_cb(0, last, 1, buf, 512) < 0);
    assert(tud_msc_write10_cb(0, last, 512, buf, 1) < 0);
    assert(tud_msc_write10_cb(0, last + 1, 0, buf, 1) < 0);
    assert(tud_msc_write10_cb(0, UINT32_MAX, 0, buf, 512) < 0);
    assert(tud_msc_write10_cb(0, 0, 0, buf, UINT32_MAX) < 0);
    assert(tud_msc_read10_cb(0, last, 511, buf, 2) < 0);
    assert(tud_msc_read10_cb(0, last, 0, NULL, 1) < 0);
    assert(program_count == programs && erase_count == erases && write_events == events);
}

static void test_block(uint32_t lba) {
    uint8_t data[4096];
    const uint8_t *flash = fake_flash + KBD_STORAGE_OFFSET + lba * 512;
    const unsigned programs = program_count, bytes = programmed_bytes;

    memset(data, 0x5a, sizeof data);
    assert(tud_msc_write10_cb(0, lba, 0, data, sizeof data) == 4096);
    assert(!memcmp(data, flash, sizeof data) && !interrupts_disabled && write_events == 2);
    assert(erase_count == 0 && program_count == programs + 1 && programmed_bytes == bytes + 4096);
    assert(tud_msc_write10_cb(0, lba, 0, data, sizeof data) == 4096);
    assert(erase_count == 0 && program_count == programs + 1 && programmed_bytes == bytes + 4096);

    memset(data, 0xa5, sizeof data);
    assert(tud_msc_write10_cb(0, lba, 0, data, sizeof data) == 4096);
    assert(!memcmp(data, flash, sizeof data) && !interrupts_disabled);
    assert(erase_count == 1 && program_count == programs + 2 && programmed_bytes == bytes + 8192);
    puts("4 KiB write: blank 0 erases, repeat 0 writes, overwrite 1 erase");
}

// Replay partial and crossing writes against a separate byte-for-byte model.
static void test_ranges(uint32_t lba) {
    uint8_t expected[3 * 4096], data[4096], result[4096];
    const uint8_t *flash = fake_flash + KBD_STORAGE_OFFSET + lba * 512;
    memcpy(expected, flash, sizeof expected);
    for (unsigned i = 0; i < 256; ++i) {
        const unsigned pos = (4095 + i * 283) % 8192;
        const unsigned len = 1 + (i * 997 + 4095) % 4096;
        const unsigned sector = lba + pos / 512, offset = pos % 512;
        for (unsigned j = 0; j < len; ++j) {
            data[j] = i % 5 == 0 ? 0xff : (uint8_t)(i + j);
        }
        memcpy(expected + pos, data, len);
        assert(tud_msc_write10_cb(0, sector, offset, data, len) == (int32_t)len);
        assert(!interrupts_disabled && !memcmp(flash, expected, sizeof expected));
        assert(tud_msc_read10_cb(0, sector, offset, result, len) == (int32_t)len);
        assert(!memcmp(data, result, len));
    }
    const unsigned programs = program_count, erases = erase_count;
    uint8_t cmd[16] = {0x35};
    assert(tud_msc_scsi_cb(0, cmd, NULL, 0) == 0);
    cmd[0] = 0x91;
    assert(tud_msc_scsi_cb(0, cmd, NULL, 0) == 0);
    cmd[0] = 0xff;
    assert(tud_msc_scsi_cb(0, cmd, NULL, 0) < 0 && sense == SCSI_SENSE_ILLEGAL_REQUEST);
    assert(tud_msc_start_stop_cb(0, 0, false, true));
    assert(usb_storage_init() && !memcmp(flash, expected, sizeof expected));
    assert(program_count == programs && erase_count == erases && error_events == 0);
    puts("256 byte-range writes, neighbour preservation, sync, eject and reinit passed");
}

static void test_neighbour_failure(uint32_t lba) {
    // Two nonblank pages separated by a blank one require two program calls.
    uint8_t byte = 0x44;
    assert(tud_msc_write10_cb(0, lba, 0, &byte, 1) == 1);
    assert(tud_msc_write10_cb(0, lba + 1, 0, &byte, 1) == 1);
    drop_next_program = true;
    byte = 0x88;
    assert(tud_msc_write10_cb(0, lba + 1, 0, &byte, 1) < 0);
    const uint8_t *flash = fake_flash + KBD_STORAGE_OFFSET + lba * KBD_BLOCK_SIZE;
    // The requested byte succeeded, but restoration of its neighbour failed.
    assert(flash[KBD_BLOCK_SIZE] == byte && flash[0] == 0xff);
    assert(error_events == 1 && !interrupts_disabled && !drop_next_program);
}

int main(void) {
    uint8_t data = 0x5a;
    memset(fake_flash, 0xff, sizeof fake_flash);
    assert(!tud_msc_is_writable_cb(0));
    assert(tud_msc_write10_cb(0, 0, 0, &data, 1) < 0);
    drop_next_program = true;
    assert(!usb_storage_init() && !tud_msc_test_unit_ready_cb(0));
    assert(!interrupts_disabled && !drop_next_program);
    assert(usb_storage_init() && tud_msc_is_writable_cb(0));
    uint32_t sectors;
    uint16_t size;
    tud_msc_capacity_cb(0, &sectors, &size);
    assert(sectors == KBD_VOLUME_SECTORS && size == 512);
    const uint32_t lba = (KBD_DATA_START_SECTOR + 7u) & ~7u;
    test_bounds(sectors - 1);
    test_block(lba);
    test_ranges(lba);
    test_neighbour_failure(lba + 24);

    drop_next_program = true;
    assert(tud_msc_write10_cb(0, sectors - 1, 511, &data, 1) < 0);
    assert(error_events == 2 && !interrupts_disabled && !drop_next_program);
    assert(tud_msc_write10_cb(0, sectors - 1, 511, &data, 1) == 1);
    assert(fake_flash[KBD_STORAGE_OFFSET + KBD_STORAGE_BYTES - 1] == data);
    puts("Detected format, neighbour restore and WRITE(10) failures, last byte retry passed");
    return 0;
}
