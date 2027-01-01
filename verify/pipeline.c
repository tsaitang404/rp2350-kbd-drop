#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "tusb.h"
#include "device/usbd_pvt.h"
#include "device/dcd.h"
#include "flash_mock.h"
#include "usb_storage.h"
#include "usb_descriptors.h"
#include "led_status.h"

static uint8_t endpoint, *queued;
static uint16_t expected;
static unsigned errors, stalls, overlaps;
static uint8_t data[240 * 512];
static uint8_t *target;
static unsigned submitted, total;
static bool writing;

void led_status_set(led_state_t state) { assert(state == LED_STATE_ERROR); ++errors; }
void led_status_storage_write(void) {}

bool usbd_open_edpt_pair(uint8_t rp, const uint8_t *desc, uint8_t count, uint8_t type,
                         uint8_t *out, uint8_t *in) {
    assert(!rp && count == 2 && type == TUSB_XFER_BULK);
    *out = desc[2];
    *in = desc[9];
    assert(*out == 1 && *in == 0x82 && desc[4] == 64 && desc[11] == 64);
    return true;
}

bool usbd_edpt_xfer(uint8_t rp, uint8_t ep, uint8_t *buf, uint16_t len) {
    assert(!queued && !rp && !interrupts_disabled);
    queued = buf;
    expected = len;
    endpoint = ep;
    if (ep == 1 && len != sizeof(msc_cbw_t)) {
        assert(writing && len <= 4096 && submitted + len <= total);
        // Model the earliest possible arrival of the next OUT payload. If
        // the write still references this buffer the readback test will fail.
        if (submitted && memcmp(target, data, submitted)) ++overlaps;
        memcpy(buf, data + submitted, len);
        submitted += len;
    }
    if (ep == 0x82 && len == sizeof(msc_csw_t)) {
        msc_csw_t status;
        memcpy(&status, buf, sizeof status);
        if (writing && status.status == MSC_CSW_STATUS_PASSED) {
            assert(submitted == total && !memcmp(target, data, total));
        }
    }
    return true;
}

void usbd_edpt_stall(uint8_t rp, uint8_t ep) { assert(ep == 1); ++stalls; }
bool usbd_edpt_stalled(uint8_t rp, uint8_t ep) { return false; }
bool usbd_edpt_busy(uint8_t rp, uint8_t ep) { return false; }
void dcd_event_handler(dcd_event_t const *e, bool in_isr) { assert(0); }
bool tud_control_status(uint8_t rp, tusb_control_request_t const *r) { assert(0); }
bool tud_control_xfer(uint8_t rp, tusb_control_request_t const *r, void *b, uint16_t n) { assert(0); }

static void finish(xfer_result_t event) {
    assert(queued);
    queued = NULL;
    assert(mscd_xfer_cb(0, endpoint, event, expected));
}

static void restart(void) {
    queued = NULL;
    mscd_reset(0);
    const uint8_t *desc = tud_descriptor_configuration_cb(0);
    assert(mscd_open(0, (const tusb_desc_interface_t *)(desc + desc[0]),
                     desc[2] - desc[0]) == TUD_MSC_DESC_LEN);
}

static void begin(uint8_t op, unsigned lba, unsigned blocks) {
    assert(queued && endpoint == 1 && expected == sizeof(msc_cbw_t));
    writing = op == SCSI_CMD_WRITE_10;
    submitted = 0;
    total = 512 * blocks;
    target = fake_flash + KBD_STORAGE_OFFSET + 512 * lba;
    msc_cbw_t cbw = {
        .signature = MSC_CBW_SIGNATURE, .tag = 23, .total_bytes = total,
        .dir = op == SCSI_CMD_READ_10 ? 0x80 : 0, .cmd_len = op == 0x91 ? 16 : 10,
        .command = {op, 0, 0, 0, lba >> 8, lba, 0, blocks >> 8, blocks}
    };
    memcpy(queued, &cbw, sizeof cbw);
    finish(XFER_RESULT_SUCCESS);
}

static void status(bool success) {
    msc_csw_t csw;
    assert(queued && endpoint == 0x82 && expected == sizeof csw);
    memcpy(&csw, queued, sizeof csw);
    assert(csw.signature == MSC_CSW_SIGNATURE && csw.tag == 23);
    assert(csw.status == (success ? MSC_CSW_STATUS_PASSED : MSC_CSW_STATUS_FAILED));
    if (success) assert(!csw.data_residue);
    finish(XFER_RESULT_SUCCESS);
}

static void roundtrip(unsigned lba, unsigned blocks) {
    const unsigned previous = overlaps;
    static uint8_t seed;
    ++seed;
    for (unsigned i = 0; i < sizeof data; ++i) data[i] = (uint8_t)(i * 47 + i / 512 + seed);
    begin(SCSI_CMD_WRITE_10, lba, blocks);
    for (unsigned n = 0; n < total;) {
        assert(endpoint == 1 && expected && expected <= total - n);
        n += expected;
        finish(XFER_RESULT_SUCCESS);
        assert(!memcmp(target, data, n));
    }
    status(true);
    assert(overlaps - previous == (blocks - 1) / 8);
    begin(SCSI_CMD_READ_10, lba, blocks);
    for (unsigned n = 0; n < total;) {
        assert(endpoint == 0x82 && expected && expected <= total - n);
        assert(!memcmp(queued, data + n, expected));
        n += expected;
        finish(XFER_RESULT_SUCCESS);
    }
    status(true);
}

int main(void) {
    memset(fake_flash, 0xff, sizeof fake_flash);
    assert(usb_storage_init());
    usb_descriptors_set_mode(APP_MODE_STORAGE);
    mscd_init();
    restart();
    const unsigned sizes[] = {1, 7, 8, 9, 16, 17, 65, 240};
    for (unsigned i = 0; i < sizeof sizes / sizeof sizes[0]; ++i) {
        roundtrip(1536, sizes[i]);
        roundtrip(1542, sizes[i]);
    }
    printf("Aligned, crossing, short and exact final blocks passed, %u overlapping transfers\n", overlaps);
    begin(0x35, 0, 0);
    status(true);
    begin(0x91, 0, 0);
    status(true);
    assert(!errors && !stalls);

    // Fail the first block with another in flight. Discard the latter.
    begin(SCSI_CMD_WRITE_10, 2048, 24);
    drop_next_program = true;
    finish(XFER_RESULT_SUCCESS);
    assert(errors == 1 && endpoint == 1);
    finish(XFER_RESULT_SUCCESS);
    status(false);
    assert(stalls == 1);
    for (unsigned i = 0; i < 24 * 512; ++i) assert(target[i] == 0xff);
    restart();
    roundtrip(2048, 24);

    // Fail the last block of an exact multiple; success must not escape.
    begin(SCSI_CMD_WRITE_10, 2080, 16);
    finish(XFER_RESULT_SUCCESS);
    drop_next_program = true;
    finish(XFER_RESULT_SUCCESS);
    status(false);
    assert(errors == 2 && !memcmp(target, data, 4096));
    assert(target[4096] == 0xff);

    begin(SCSI_CMD_WRITE_10, 2104, 16);
    finish(XFER_RESULT_FAILED);
    status(false);
    assert(target[0] == 0xff);
    restart();
    begin(SCSI_CMD_WRITE_10, 2112, 16);
    drop_next_program = true;
    finish(XFER_RESULT_SUCCESS);
    restart();
    roundtrip(2112, 16);
    begin(SCSI_CMD_WRITE_10, KBD_VOLUME_SECTORS - 8, 16);
    finish(XFER_RESULT_SUCCESS);
    status(false);
    assert(target[0] == 0xff);
    restart();
    roundtrip(KBD_VOLUME_SECTORS - 8, 8);
    puts("PASS: status ordering, transport failure, bounds, flash faults, reset, retry and sync");
    return 0;
}
