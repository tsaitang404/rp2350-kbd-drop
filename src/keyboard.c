#include "keyboard.h"

#include <string.h>

#include "kbd_config.h"
#include "led_status.h"
#include "tusb.h"
#include "pico/time.h"

static bool pending_cr;
static hid_keyboard_report_t input_report;
static uint8_t host_leds;
static uint32_t chars_per_second;
static uint64_t next_key_us;
static uint32_t fractional_us;

// TinyUSB runs these callbacks from the same task that submits reports.
static enum { TX_IDLE, TX_PENDING, TX_DONE, TX_FAILED } tx;

void tud_hid_report_complete_cb(uint8_t instance, const uint8_t *report, uint16_t len) {
    if (instance == 0 && tx == TX_PENDING) {
        tx = len == sizeof(input_report) && report &&
             memcmp(report, &input_report, len) == 0 ? TX_DONE : TX_FAILED;
    }
}

void tud_hid_report_failed_cb(uint8_t instance, hid_report_type_t type,
                              const uint8_t *report, uint16_t transferred) {
    (void)report;
    (void)transferred;
    if (instance == 0 && type == HID_REPORT_TYPE_INPUT && tx == TX_PENDING) {
        tx = TX_FAILED;
    }
}

// The single keyboard interface has no report ID. The status LED is reserved
// for device state, so keep the host's lock-key LEDs as a separate report.
uint16_t tud_hid_get_report_cb(uint8_t instance, uint8_t report_id,
                               hid_report_type_t type, uint8_t *buffer,
                               uint16_t requested) {
    if (instance != 0 || report_id != KBD_HID_REPORT_ID || !buffer || !requested) {
        return 0;
    }
    if (type == HID_REPORT_TYPE_OUTPUT) {
        buffer[0] = host_leds;
        return 1;
    }
    if (type != HID_REPORT_TYPE_INPUT) {
        return 0;
    }
    const uint16_t count = requested < sizeof(input_report)
                               ? requested : sizeof(input_report);
    memcpy(buffer, &input_report, count);
    return count;
}

void tud_hid_set_report_cb(uint8_t instance, uint8_t report_id,
                           hid_report_type_t type, const uint8_t *buffer,
                           uint16_t length) {
    if (instance == 0 && report_id == KBD_HID_REPORT_ID &&
        type == HID_REPORT_TYPE_OUTPUT && buffer && length > 0) {
        host_leds = buffer[0];
    }
}

static bool ascii_to_key(uint8_t byte, uint8_t *modifier, uint8_t *keycode) {
    *modifier = 0;
    *keycode = 0;

    if (byte >= 'a' && byte <= 'z') {
        *keycode = HID_KEY_A + (byte - 'a');
        return true;
    }
    if (byte >= 'A' && byte <= 'Z') {
        *modifier = KEYBOARD_MODIFIER_LEFTSHIFT;
        *keycode = HID_KEY_A + (byte - 'A');
        return true;
    }
    if (byte >= '1' && byte <= '9') {
        *keycode = HID_KEY_1 + (byte - '1');
        return true;
    }
    if (byte == '0') {
        *keycode = HID_KEY_0;
        return true;
    }

    switch (byte) {
        case ' ': *keycode = HID_KEY_SPACE; return true;
        case '-': *keycode = HID_KEY_MINUS; return true;
        case '_': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_MINUS; return true;
        case '=': *keycode = HID_KEY_EQUAL; return true;
        case '+': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_EQUAL; return true;
        case '[': *keycode = HID_KEY_BRACKET_LEFT; return true;
        case '{': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_BRACKET_LEFT; return true;
        case ']': *keycode = HID_KEY_BRACKET_RIGHT; return true;
        case '}': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_BRACKET_RIGHT; return true;
        case '\\': *keycode = HID_KEY_BACKSLASH; return true;
        case '|': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_BACKSLASH; return true;
        case ';': *keycode = HID_KEY_SEMICOLON; return true;
        case ':': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_SEMICOLON; return true;
        case '\'': *keycode = HID_KEY_APOSTROPHE; return true;
        case '"': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_APOSTROPHE; return true;
        case '`': *keycode = HID_KEY_GRAVE; return true;
        case '~': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_GRAVE; return true;
        case ',': *keycode = HID_KEY_COMMA; return true;
        case '<': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_COMMA; return true;
        case '.': *keycode = HID_KEY_PERIOD; return true;
        case '>': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_PERIOD; return true;
        case '/': *keycode = HID_KEY_SLASH; return true;
        case '?': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_SLASH; return true;
        case '!': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_1; return true;
        case '@': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_2; return true;
        case '#': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_3; return true;
        case '$': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_4; return true;
        case '%': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_5; return true;
        case '^': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_6; return true;
        case '&': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_7; return true;
        case '*': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_8; return true;
        case '(': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_9; return true;
        case ')': *modifier = KEYBOARD_MODIFIER_LEFTSHIFT; *keycode = HID_KEY_0; return true;
        default: return false;
    }
}

static bool send_report(uint8_t modifier, uint8_t keycode) {
    const absolute_time_t deadline = make_timeout_time_ms(10000);
    while (!tud_hid_ready()) {
        if (!tud_ready() || time_reached(deadline)) return false;
        keyboard_service();
    }

    input_report.modifier = modifier;
    input_report.keycode[0] = keycode;
    tx = TX_PENDING;
    if (!tud_hid_keyboard_report(KBD_HID_REPORT_ID, modifier, input_report.keycode)) {
        tx = TX_FAILED;
    }
    while (tx == TX_PENDING) {
        if (!tud_ready() || time_reached(deadline)) {
            tx = TX_FAILED;
            break;
        }
        keyboard_service();
    }
    return tx == TX_DONE;
}

static bool send_key(uint8_t modifier, uint8_t keycode) {
    // Pace complete characters on an absolute clock. A stalled host must
    // never leave a backlog of presses to replay at maximum speed.
    const uint64_t now = time_us_64();
    if (!next_key_us || now > next_key_us + 1000u) {
        next_key_us = now;
        fractional_us = 0;
    }
    fractional_us += 1000000u;
    next_key_us += fractional_us / chars_per_second;
    fractional_us %= chars_per_second;

    bool ok = send_report(modifier, keycode);
    if (ok && chars_per_second <= 250u) {
        // Keep the old 2 ms press at the compatibility rate. At lower rates
        // spend the extra time with all keys up, avoiding OS auto-repeat.
        while (time_us_64() < now + 2000u && tud_ready()) keyboard_service();
    }
    if (!ok || !send_report(0, 0)) {
        // Never replay a possibly delivered press. Try only to clear keys.
        input_report = (hid_keyboard_report_t){0};
        if (tud_hid_ready()) (void)send_report(0, 0);
        next_key_us = 0;
        return false;
    }
    while (time_us_64() < next_key_us) {
        if (!tud_ready()) return false;
        keyboard_service();
    }
    return tud_ready();
}

void keyboard_init(uint32_t speed) {
    chars_per_second = speed && speed <= KBD_MAX_SPEED ? speed : KBD_DEFAULT_SPEED;
    next_key_us = 0;
    fractional_us = 0;
    tx = TX_IDLE;
    input_report = (hid_keyboard_report_t){0};
    pending_cr = false;
}

bool keyboard_send_ascii_byte(uint8_t byte) {
    if (byte == '\r') {
        pending_cr = true;
        return send_key(0, HID_KEY_ENTER);
    }
    if (byte == '\n') {
        if (pending_cr) {
            pending_cr = false;
            return true;
        }
        return send_key(0, HID_KEY_ENTER);
    }
    pending_cr = false;

    if (byte == '\t') {
        return send_key(0, HID_KEY_TAB);
    }

    uint8_t modifier;
    uint8_t keycode;
    if (!ascii_to_key(byte, &modifier, &keycode)) {
        return false;
    }
    return send_key(modifier, keycode);
}

bool keyboard_send_ascii(const uint8_t *bytes, size_t length) {
    for (size_t i = 0; i < length; ++i) {
        if (!keyboard_send_ascii_byte(bytes[i])) {
            return false;
        }
    }
    return true;
}

bool keyboard_send_filename(const char *name) {
    for (const uint8_t *p = (const uint8_t *)name; *p != '\0'; ++p) {
        if (*p > 0x7f || *p == '\r' || *p == '\n') {
            return false;
        }
        if (!keyboard_send_ascii_byte(*p)) {
            return false;
        }
    }
    return true;
}

bool keyboard_pause_ms(uint32_t ms) {
    if (!ms) return tud_ready();
    // The preceding key is up. Keep servicing USB and LEDs, then resume at
    // the configured speed without trying to recover the time spent paused.
    const absolute_time_t deadline = make_timeout_time_ms(ms);
    next_key_us = 0;
    while (!time_reached(deadline)) {
        if (!tud_ready()) return false;
        keyboard_service();
    }
    return tud_ready();
}

void keyboard_service(void) {
    tud_task_ext(0, false);
    led_status_task();
}
