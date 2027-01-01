#include "usb_descriptors.h"

#include <string.h>

#include "tusb.h"

#define USB_VID          0xCafe
#define USB_PID_KEYBOARD 0x4070
#define USB_PID_STORAGE  0x4071
#define USB_BCD          0x0100

#define ITF_NUM_HID      0
#define ITF_NUM_MSC      0
#define EPNUM_HID        0x81
#define EPNUM_MSC_OUT    0x01
#define EPNUM_MSC_IN     0x82

static app_mode_t descriptor_mode = APP_MODE_KEYBOARD;

static tusb_desc_device_t desc_device = {
    .bLength            = sizeof(tusb_desc_device_t),
    .bDescriptorType    = TUSB_DESC_DEVICE,
    .bcdUSB             = 0x0200,
    .bDeviceClass       = 0x00,
    .bDeviceSubClass    = 0x00,
    .bDeviceProtocol    = 0x00,
    .bMaxPacketSize0    = CFG_TUD_ENDPOINT0_SIZE,
    .idVendor           = USB_VID,
    .idProduct          = USB_PID_KEYBOARD,
    .bcdDevice          = USB_BCD,
    .iManufacturer      = 0x01,
    .iProduct           = 0x02,
    .iSerialNumber      = 0x03,
    .bNumConfigurations = 0x01,
};

uint8_t const desc_hid_report[] = {
    TUD_HID_REPORT_DESC_KEYBOARD()
};

#define CONFIG_HID_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_HID_DESC_LEN)
#define CONFIG_MSC_TOTAL_LEN (TUD_CONFIG_DESC_LEN + TUD_MSC_DESC_LEN)

static uint8_t const desc_hid_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, CONFIG_HID_TOTAL_LEN,
                          TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    TUD_HID_DESCRIPTOR(ITF_NUM_HID, 4, HID_ITF_PROTOCOL_KEYBOARD,
                       sizeof(desc_hid_report), EPNUM_HID, 8, 1)
};

static uint8_t const desc_msc_configuration[] = {
    TUD_CONFIG_DESCRIPTOR(1, 1, 0, CONFIG_MSC_TOTAL_LEN,
                          TUSB_DESC_CONFIG_ATT_REMOTE_WAKEUP, 100),
    TUD_MSC_DESCRIPTOR(ITF_NUM_MSC, 4, EPNUM_MSC_OUT, EPNUM_MSC_IN, 64)
};

void usb_descriptors_set_mode(app_mode_t mode) {
    descriptor_mode = mode;
    desc_device.idProduct = mode == APP_MODE_STORAGE ? USB_PID_STORAGE : USB_PID_KEYBOARD;
}

uint8_t const *tud_descriptor_device_cb(void) {
    return (uint8_t const *)&desc_device;
}

uint8_t const *tud_descriptor_configuration_cb(uint8_t index) {
    (void)index;
    return descriptor_mode == APP_MODE_STORAGE
               ? desc_msc_configuration
               : desc_hid_configuration;
}

uint8_t const *tud_hid_descriptor_report_cb(uint8_t instance) {
    (void)instance;
    return desc_hid_report;
}

uint16_t const *tud_descriptor_string_cb(uint8_t index, uint16_t langid) {
    (void)langid;
    static uint16_t descriptor_string[64];
    static const char *const strings[] = {
        "",
        "RP2350 file keyboard",
        "USB File Keyboard",
        "RP2350-KBD-DROP",
        "Keyboard",
        "Storage",
    };

    if (index == 0) {
        descriptor_string[1] = 0x0409;
        descriptor_string[0] = (uint16_t)((TUSB_DESC_STRING << 8) | 4);
        return descriptor_string;
    }

    const uint8_t string_index = descriptor_mode == APP_MODE_STORAGE &&
                                         (index == 2 || index == 4)
                                     ? 5
                                     : index;
    if (string_index >= sizeof(strings) / sizeof(strings[0]) ||
        strings[string_index] == NULL) {
        return NULL;
    }

    const char *string = strings[string_index];
    size_t length = strlen(string);
    if (length > 63) {
        length = 63;
    }
    for (size_t i = 0; i < length; ++i) {
        descriptor_string[1 + i] = string[i];
    }
    descriptor_string[0] = (uint16_t)((TUSB_DESC_STRING << 8) | (2 * length + 2));
    return descriptor_string;
}
