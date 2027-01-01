#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <openssl/sha.h>

#include "file_output.h"
#include "keyboard.h"

typedef struct {
    const char *name;
    const uint8_t *data;
    size_t length;
} fixture_t;

static const uint8_t raw_png[] = {0x89, 'P', 'N', 'G', 0x0d, 0x0a};
static const uint8_t ascii_text[] = "abc";
static const uint8_t already_base64[] = "iVBORw0KGgo=";
static const uint8_t utf8_text[] = {0xe4, 0xbd, 0xa0, 0xe5, 0xa5, 0xbd};

static fixture_t fixtures[] = {
    {"already.b64", already_base64, sizeof(already_base64) - 1},
    {"image.bin", raw_png, sizeof(raw_png)},
    {"text.txt", ascii_text, sizeof(ascii_text) - 1},
    {"utf8.txt", utf8_text, sizeof(utf8_text)},
};
static size_t fixture_count = sizeof(fixtures) / sizeof(fixtures[0]);

static char output[2048];
static size_t output_length;
static unsigned pauses;
static uint32_t expected_delay;
static bool fail_pause;
static bool fail_read;

void keyboard_service(void) {}

bool keyboard_pause_ms(uint32_t ms) {
    assert(output_length && output[output_length - 1] == '\n');
    assert(ms == expected_delay);
    if (ms) ++pauses;
    return !fail_pause;
}

static void append_bytes(const uint8_t *bytes, size_t length) {
    assert(output_length + length < sizeof(output));
    memcpy(output + output_length, bytes, length);
    output_length += length;
}

size_t volume_list_files(volume_file_t *files, size_t capacity) {
    assert(capacity >= fixture_count);
    for (size_t i = 0; i < fixture_count; ++i) {
        memset(&files[i], 0, sizeof(files[i]));
        strncpy(files[i].name, fixtures[i].name, sizeof(files[i].name) - 1);
        files[i].size = fixtures[i].length;
    }
    return fixture_count;
}

bool volume_iterate_file(const volume_file_t *file, volume_bytes_cb_t callback,
                         void *context) {
    for (size_t i = 0; i < fixture_count; ++i) {
        if (strcmp(file->name, fixtures[i].name) == 0) {
            for (size_t pos = 0; pos < fixtures[i].length; pos += KBD_BLOCK_SIZE) {
                if (fail_read && pos) return false;
                size_t n = fixtures[i].length - pos;
                if (n > KBD_BLOCK_SIZE) n = KBD_BLOCK_SIZE;
                if (!callback(fixtures[i].data + pos, n, context)) return false;
            }
            return true;
        }
    }
    return false;
}

bool keyboard_send_ascii(const uint8_t *bytes, size_t length) {
    append_bytes(bytes, length);
    return true;
}

bool keyboard_send_ascii_byte(uint8_t byte) {
    append_bytes(&byte, 1);
    return true;
}

bool keyboard_send_filename(const char *name) {
    append_bytes((const uint8_t *)name, strlen(name));
    return true;
}

static void check_files(const char *png, const char *utf8) {
    char expected[1024];
    int n = snprintf(expected, sizeof(expected),
        "already.b64\n929e08d597feae564ce98003c4a47ff5239a5b93681d186eda3a9871e5b62644\niVBORw0KGgo=\n"
        "image.bin\n823ceb99fcef5252333ede1b2202341c3b287b6d47571963e6b0ddf393a24f82\n%s\n"
        "text.txt\nba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad\nabc\n"
        "utf8.txt\n670d9743542cae3ea7ebe36af56bd53648b0a1126162e78d81a32934a711302e\n%s",
        png, utf8);
    assert(n > 0 && (size_t)n < sizeof(expected));
    assert(output_length == (size_t)n && !memcmp(output, expected, output_length));
}

static void check_lines(size_t bytes, typing_config_t config) {
    static const uint8_t zeros[1024] = {0};
    assert(bytes <= sizeof(zeros));
    fixtures[0] = (fixture_t){"test", zeros, bytes};
    fixture_count = 1;
    pauses = output_length = 0;
    expected_delay = config.base64_line_delay_ms;
    assert(file_output_all(&config));
    assert(!memcmp(output, "test\n", 5));
    unsigned char hash[SHA256_DIGEST_LENGTH];
    assert(SHA256(zeros, bytes, hash));
    size_t pos = 5;
    for (size_t i = 0; i < sizeof(hash); ++i) {
        char pair[3];
        snprintf(pair, sizeof(pair), "%02x", hash[i]);
        assert(!memcmp(output + pos, pair, 2));
        pos += 2;
    }
    assert(output[pos++] == '\n');

    const size_t chars = (bytes + 2) / 3 * 4;
    const size_t padding = (3 - bytes % 3) % 3;
    const size_t width = config.base64_line_length;
    for (size_t i = 0; i < chars; ++i) {
        if (width && i && i % width == 0) assert(output[pos++] == '\n');
        assert(output[pos++] == (i < chars - padding ? 'A' : '='));
    }
    assert(output_length == pos);
    assert(pauses == (width && chars && expected_delay ? (chars - 1) / width : 0));
}

int main(void) {
    typing_config_t config = TYPING_CONFIG_DEFAULTS;
    assert(file_output_all(&config));
    assert(pauses == 0);
    check_files("iVBORw0K", "5L2g5aW9");

    // Only generated Base64 wraps. File separators never add a pause.
    typing_config_t custom = config;
    custom.base64_line_length = 4;
    custom.base64_line_delay_ms = expected_delay = 37;
    output_length = 0;
    assert(file_output_all(&custom));
    check_files("iVBO\nRw0K", "5L2g\n5aW9");
    assert(pauses == 2);

    check_lines(0, config);
    for (size_t n = 189; n <= 195; ++n) check_lines(n, config);
    check_lines(1024, config);
    custom.base64_line_length = 0;
    check_lines(1024, custom);
    custom.base64_line_length = 76;
    custom.base64_line_delay_ms = 0;
    check_lines(513, custom);

    fail_read = true;
    output_length = 0;
    assert(!file_output_all(&config) && !output_length);
    fail_read = false;
    fail_pause = true;
    expected_delay = 20;
    output_length = 0;
    assert(!file_output_all(&config));
    assert(output_length == 5 + 65 + 256 + 1 && output[output_length - 1] == '\n');
    return 0;
}
