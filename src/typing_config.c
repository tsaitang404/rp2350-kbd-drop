#include "typing_config.h"

#include <string.h>
#include <strings.h>

#include "flash_volume.h"

// Only read at boot in keyboard mode. Keep buffers off the Pico's small stack.
static char text[4096 + 1];

static bool append(const uint8_t *bytes, size_t length, void *context) {
    size_t *used = context;
    if (length > sizeof(text) - 1 - *used || memchr(bytes, 0, length)) {
        return false;
    }
    memcpy(text + *used, bytes, length);
    *used += length;
    return true;
}

static char *trim(char *s) {
    s += strspn(s, " \t");
    size_t n = strlen(s);
    while (n && (s[n - 1] == ' ' || s[n - 1] == '\t')) s[--n] = 0;
    return s;
}

static uint32_t number(const char *s, uint32_t min, uint32_t max, uint32_t fallback) {
    if (!*s) return fallback;
    uint32_t value = 0;
    for (; *s; ++s) {
        if (*s < '0' || *s > '9') return fallback;
        value = value * 10u + (unsigned)(*s - '0');
        if (value > max) return fallback;
    }
    return value >= min ? value : fallback;
}

typing_config_t typing_config_load(void) {
    typing_config_t result = TYPING_CONFIG_DEFAULTS;
    static volume_file_t file;
    size_t used = 0;
    if (!volume_find_file(".config.ini", &file) || file.size >= sizeof(text) ||
        !volume_iterate_file(&file, append, &used) || used != file.size) {
        return result;
    }
    text[used] = 0;
    char *next = text;
    if (used >= 3 && memcmp(text, "\xef\xbb\xbf", 3) == 0) next += 3;

    bool keyboard = true; // Also accept a simple Speed= line without a section.
    while (*next) {
        char *line = next;
        next += strcspn(line, "\r\n");
        if (*next) *next++ = 0;
        line[strcspn(line, "#;")] = 0;
        line = trim(line);
        if (*line == '[') {
            keyboard = strcasecmp(line, "[Keyboard]") == 0;
            continue;
        }
        char *value = strchr(line, '=');
        if (!keyboard || !value) continue;
        *value++ = 0;
        char *key = trim(line);
        value = trim(value);
        if (strcasecmp(key, "Speed") == 0) {
            result.speed = number(value, 1, KBD_MAX_SPEED, KBD_DEFAULT_SPEED);
        } else if (strcasecmp(key, "Delay") == 0) {
            result.delay_ms = number(value, 1000, 60000, KBD_DEFAULT_DELAY_MS);
        } else if (strcasecmp(key, "Base64LineLength") == 0) {
            const uint32_t width = number(value, 0, 4096, KBD_DEFAULT_BASE64_LINE_LENGTH);
            result.base64_line_length = width % 4 == 0 ? width : KBD_DEFAULT_BASE64_LINE_LENGTH;
        } else if (strcasecmp(key, "Base64LineDelay") == 0) {
            result.base64_line_delay_ms = number(value, 0, 1000, KBD_DEFAULT_BASE64_LINE_DELAY_MS);
        }
    }
    return result;
}
