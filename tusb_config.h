#ifndef _TUSB_CONFIG_H_
#define _TUSB_CONFIG_H_

// The Pico SDK routes both RP2040 and RP2350 through TinyUSB's RP2040
// portable layer. RP2350 has no separate OPT_MCU_RP2350 value in TinyUSB.
#define CFG_TUSB_MCU             OPT_MCU_RP2040
#define CFG_TUSB_OS              OPT_OS_PICO
#define CFG_TUSB_RHPORT0_MODE    OPT_MODE_DEVICE
#define CFG_TUSB_RHPORT1_MODE    OPT_MODE_NONE

#define CFG_TUSB_MEM_SECTION
#define CFG_TUSB_MEM_ALIGN       __attribute__((aligned(4)))

#define CFG_TUD_ENDPOINT0_SIZE   64
#define CFG_TUD_HID              1
#define CFG_TUD_MSC              1
#define CFG_TUD_CDC              0

#define CFG_TUD_HID_EP_BUFSIZE   8
// Receive up to a flash erase block per callback. USB bulk packets remain
// 64 bytes and the logical disk sector size remains 512 bytes.
#define CFG_TUD_MSC_EP_BUFSIZE   4096

#endif
