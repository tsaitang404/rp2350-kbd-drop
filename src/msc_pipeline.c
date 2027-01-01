// TinyUSB's public WRITE(10) callback omits the remaining command length.
// Build the reviewed driver in this translation unit so we can identify the
// last transfer without guessing from packet size or patching the SDK.
#include "class/msc/msc_device.h"
#include "flash_volume.h"

static int32_t stage_write(uint8_t lun, uint32_t lba, uint32_t offset,
                           uint8_t *buffer, uint32_t length);

#define tud_msc_write10_cb stage_write
#define mscd_xfer_cb tinyusb_msc_xfer
#include "class/msc/msc_device.c"
#undef mscd_xfer_cb
#undef tud_msc_write10_cb

_Static_assert(CFG_TUD_MSC_EP_BUFSIZE == KBD_FLASH_SECTOR_SIZE, "One block per buffer");

// Only the USB task accesses this buffer. The USB IRQ writes exclusively to
// TinyUSB's own endpoint buffer and queues a completion for the same task.
static struct {
    uint8_t data[CFG_TUD_MSC_EP_BUFSIZE] __attribute__((aligned(4)));
    uint32_t lba;
    uint8_t lun;
    bool pending;
    bool failed;
} staged;

static int32_t stage_write(uint8_t lun, uint32_t lba, uint32_t offset,
                           uint8_t *buffer, uint32_t length) {
    const uint32_t done = _mscd_itf.xferred_len;
    const uint32_t total = _mscd_itf.cbw.total_bytes;
    if (done == 0) {
        // A new command, including the first command after a transport reset.
        staged.failed = false;
        if (rdwr10_get_blocksize(&_mscd_itf.cbw) != KBD_BLOCK_SIZE ||
            total != rdwr10_get_blockcount(&_mscd_itf.cbw) * KBD_BLOCK_SIZE ||
            lba >= volume_sector_count() || total > (volume_sector_count() - lba) * KBD_BLOCK_SIZE) {
            return -1;
        }
    }
    // A failed commit may already have one OUT transfer in flight. Consume
    // that completion as an error, never commit its data or send success.
    if (staged.failed || done >= total || !length || length > total - done) {
        return -1;
    }
    if (length == total - done || length != sizeof staged.data || offset) {
        // Includes exact multiples of 4096. The stock driver can issue its
        // command status immediately after this synchronous write returns.
        return tud_msc_write10_cb(lun, lba, offset, buffer, length);
    }
    memcpy(staged.data, buffer, length);
    staged.lba = lba;
    staged.lun = lun;
    staged.pending = true;
    return (int32_t)length;
}

bool mscd_xfer_cb(uint8_t rhport, uint8_t ep_addr, xfer_result_t event, uint32_t length) {
    if (event != XFER_RESULT_SUCCESS && _mscd_itf.stage == MSC_STAGE_DATA &&
        _mscd_itf.cbw.command[0] == SCSI_CMD_WRITE_10) {
        // Never commit a partial or stale OUT buffer on a transport error.
        length = 0;
    }
    const bool ok = tinyusb_msc_xfer(rhport, ep_addr, event, length);
    if (staged.pending) {
        // The driver has now armed the next OUT transfer of this WRITE(10).
        // Finish this block before handling another event, including a reset.
        staged.pending = false;
        staged.failed = !ok || _mscd_itf.stage != MSC_STAGE_DATA ||
            tud_msc_write10_cb(staged.lun, staged.lba, 0, staged.data,
                               sizeof staged.data) != (int32_t)sizeof staged.data;
    }
    return ok;
}
