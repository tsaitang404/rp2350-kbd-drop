#include "usb_storage.h"

#include <string.h>

#include "class/msc/msc_device.h"
#include "flash_volume.h"
#include "led_status.h"

static bool storage_ready;

bool usb_storage_init(void) {
    storage_ready = volume_init();
    return storage_ready;
}

static void storage_msc_read_bytes(uint32_t lba, uint32_t offset,
                                   void *buffer, uint32_t length) {
    uint8_t *destination = (uint8_t *)buffer;
    while (length != 0) {
        uint8_t sector[KBD_BLOCK_SIZE];
        volume_read_sector(lba, sector);
        const uint32_t available = KBD_BLOCK_SIZE - offset;
        const uint32_t amount = length < available ? length : available;
        memcpy(destination, sector + offset, amount);
        destination += amount;
        length -= amount;
        ++lba;
        offset = 0;
    }
}

// TinyUSB MSC callbacks.
uint8_t tud_msc_get_maxlun_cb(void) {
    // TinyUSB subtracts one when it builds the GET_MAX_LUN response.
    return 1;
}

void tud_msc_inquiry_cb(uint8_t lun, uint8_t vendor_id[8],
                        uint8_t product_id[16], uint8_t product_rev[4]) {
    (void)lun;
    memset(vendor_id, ' ', 8);
    memset(product_id, ' ', 16);
    memset(product_rev, ' ', 4);
    memcpy(vendor_id, "RP2350", 6);
    memcpy(product_id, "KBD DROP", 8);
    memcpy(product_rev, "1.0", 3);
}

bool tud_msc_test_unit_ready_cb(uint8_t lun) {
    (void)lun;
    return storage_ready;
}

void tud_msc_capacity_cb(uint8_t lun, uint32_t *block_count, uint16_t *block_size) {
    (void)lun;
    *block_count = volume_sector_count();
    *block_size = KBD_BLOCK_SIZE;
}

bool tud_msc_start_stop_cb(uint8_t lun, uint8_t power_condition,
                           bool start, bool load_eject) {
    (void)lun;
    (void)power_condition;
    (void)start;
    (void)load_eject;
    // Write-through storage has no dirty data to flush at eject.
    return storage_ready;
}

bool tud_msc_prevent_allow_medium_removal_cb(uint8_t lun,
                                             uint8_t prohibit_removal,
                                             uint8_t control) {
    (void)lun;
    (void)prohibit_removal;
    (void)control;
    return true;
}

bool tud_msc_is_writable_cb(uint8_t lun) {
    (void)lun;
    return storage_ready && !volume_is_read_only();
}

static bool valid_transfer(uint32_t lba, uint32_t offset, const void *buffer, uint32_t length) {
    const uint32_t sectors = volume_sector_count();
    return storage_ready && (buffer || !length) && lba < sectors && offset < KBD_BLOCK_SIZE &&
           length <= (sectors - lba) * KBD_BLOCK_SIZE - offset;
}

int32_t tud_msc_read10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                          void *buffer, uint32_t bufsize) {
    (void)lun;
    if (!valid_transfer(lba, offset, buffer, bufsize)) {
        return -1;
    }
    storage_msc_read_bytes(lba, offset, buffer, bufsize);
    return (int32_t)bufsize;
}

int32_t tud_msc_write10_cb(uint8_t lun, uint32_t lba, uint32_t offset,
                           uint8_t *buffer, uint32_t bufsize) {
    if (!tud_msc_is_writable_cb(lun) || !valid_transfer(lba, offset, buffer, bufsize)) {
        return -1;
    }
    if (!bufsize) {
        return 0;
    }
    led_status_storage_write();
    if (!volume_write_bytes(lba, offset, buffer, bufsize)) {
        led_status_set(LED_STATE_ERROR);
        return -1;
    }
    led_status_storage_write();
    return (int32_t)bufsize;
}

int32_t tud_msc_scsi_cb(uint8_t lun, uint8_t const scsi_cmd[16],
                        void *buffer, uint16_t bufsize) {
    (void)buffer;
    // SYNCHRONIZE CACHE (10 / 16). Every successful WRITE(10) callback
    // has already committed and verified its bytes, even for partial blocks.
    if ((scsi_cmd[0] == 0x35 || scsi_cmd[0] == 0x91) && bufsize == 0) {
        if (storage_ready) {
            return 0;
        }
        tud_msc_set_sense(lun, SCSI_SENSE_NOT_READY, 0x3a, 0x00);
    } else {
        tud_msc_set_sense(lun, SCSI_SENSE_ILLEGAL_REQUEST, 0x20, 0x00);
    }
    return -1;
}
