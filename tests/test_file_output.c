#include <assert.h>
#include <stddef.h>
#include <stdint.h>
#include <string.h>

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

static const fixture_t fixtures[] = {
    {"already.b64", already_base64, sizeof(already_base64) - 1},
    {"image.bin", raw_png, sizeof(raw_png)},
    {"text.txt", ascii_text, sizeof(ascii_text) - 1},
    {"utf8.txt", utf8_text, sizeof(utf8_text)},
};

static char output[1024];
static size_t output_length;

void keyboard_service(void) {}

static void append_bytes(const uint8_t *bytes, size_t length) {
    assert(output_length + length < sizeof(output));
    memcpy(output + output_length, bytes, length);
    output_length += length;
}

size_t volume_list_files(volume_file_t *files, size_t capacity) {
    const size_t count = sizeof(fixtures) / sizeof(fixtures[0]);
    assert(capacity >= count);
    for (size_t i = 0; i < count; ++i) {
        memset(&files[i], 0, sizeof(files[i]));
        strncpy(files[i].name, fixtures[i].name, sizeof(files[i].name) - 1);
        files[i].size = fixtures[i].length;
    }
    return count;
}

bool volume_iterate_file(const volume_file_t *file, volume_bytes_cb_t callback,
                         void *context) {
    for (size_t i = 0; i < sizeof(fixtures) / sizeof(fixtures[0]); ++i) {
        if (strcmp(file->name, fixtures[i].name) == 0) {
            return callback(fixtures[i].data, fixtures[i].length, context);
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

int main(void) {
    assert(file_output_all());
    output[output_length] = '\0';
    assert(strcmp(output,
                  "already.b64\niVBORw0KGgo=\n"
                  "image.bin\niVBORw0K\n"
                  "text.txt\nabc\n"
                  "utf8.txt\n5L2g5aW9") == 0);
    return 0;
}
