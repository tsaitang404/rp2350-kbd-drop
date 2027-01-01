#include "file_output.h"

#include <string.h>

#include "kbd_config.h"
#include "keyboard.h"

typedef struct {
    uint8_t header[32];
    size_t header_length;
    bool keyboard_ascii;
    bool header_binary;
} inspect_context_t;

static bool known_binary_header(const uint8_t *header, size_t length);

static bool keyboard_ascii_byte(uint8_t byte) {
    return (byte >= 0x20 && byte <= 0x7e) ||
           byte == '\t' || byte == '\r' || byte == '\n';
}

static bool inspect_callback(const uint8_t *bytes, size_t length, void *context) {
    inspect_context_t *inspect = (inspect_context_t *)context;
    // Scanning a large text file can take longer than a blink interval.
    keyboard_service();
    for (size_t i = 0; i < length; ++i) {
        if (inspect->header_length < sizeof(inspect->header)) {
            inspect->header[inspect->header_length++] = bytes[i];
        }
        if (!keyboard_ascii_byte(bytes[i])) {
            inspect->keyboard_ascii = false;
        }
        if (inspect->header_length >= 4 &&
            known_binary_header(inspect->header, inspect->header_length)) {
            inspect->header_binary = true;
            return false;
        }
    }
    return true;
}

static bool starts_with(const uint8_t *data, size_t length,
                        const uint8_t *signature, size_t signature_length) {
    return length >= signature_length && memcmp(data, signature, signature_length) == 0;
}

static bool known_binary_header(const uint8_t *header, size_t length) {
    static const uint8_t png[] = {0x89, 'P', 'N', 'G'};
    static const uint8_t jpeg[] = {0xff, 0xd8, 0xff};
    static const uint8_t gif[] = {'G', 'I', 'F', '8'};
    static const uint8_t zip[] = {'P', 'K', 0x03, 0x04};
    static const uint8_t gzip[] = {0x1f, 0x8b};
    static const uint8_t seven_zip[] = {0x37, 0x7a, 0xbc, 0xaf, 0x27, 0x1c};
    static const uint8_t elf[] = {0x7f, 'E', 'L', 'F'};
    static const uint8_t pdf[] = {'%', 'P', 'D', 'F'};
    static const uint8_t pe[] = {'M', 'Z'};
    static const uint8_t rar[] = {'R', 'a', 'r', '!', 0x1a, 0x07};

    return starts_with(header, length, png, sizeof(png)) ||
           starts_with(header, length, jpeg, sizeof(jpeg)) ||
           starts_with(header, length, gif, sizeof(gif)) ||
           starts_with(header, length, zip, sizeof(zip)) ||
           starts_with(header, length, gzip, sizeof(gzip)) ||
           starts_with(header, length, seven_zip, sizeof(seven_zip)) ||
           starts_with(header, length, elf, sizeof(elf)) ||
           starts_with(header, length, pdf, sizeof(pdf)) ||
           starts_with(header, length, pe, sizeof(pe)) ||
           starts_with(header, length, rar, sizeof(rar));
}

file_output_kind_t file_output_classify(const volume_file_t *file) {
    inspect_context_t inspect = {
        .header_length = 0,
        .keyboard_ascii = true,
        .header_binary = false,
    };
    const bool complete = volume_iterate_file(file, inspect_callback, &inspect);
    if (inspect.header_binary) {
        // A recognised binary header wins and avoids scanning the rest of the
        // file. This also deliberately does not test whether the bytes happen
        // to look like an already encoded Base64 stream.
        return FILE_OUTPUT_BASE64;
    }
    if (known_binary_header(inspect.header, inspect.header_length)) {
        return FILE_OUTPUT_BASE64;
    }
    if (!complete) {
        return FILE_OUTPUT_BASE64;
    }
    return inspect.keyboard_ascii ? FILE_OUTPUT_ASCII : FILE_OUTPUT_BASE64;
}

typedef struct {
    uint8_t pending[3];
    size_t pending_length;
} base64_context_t;

static const char base64_alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static bool base64_emit_triplet(const uint8_t bytes[3]) {
    const char output[4] = {
        base64_alphabet[bytes[0] >> 2],
        base64_alphabet[((bytes[0] & 0x03) << 4) | (bytes[1] >> 4)],
        base64_alphabet[((bytes[1] & 0x0f) << 2) | (bytes[2] >> 6)],
        base64_alphabet[bytes[2] & 0x3f],
    };
    return keyboard_send_ascii((const uint8_t *)output, sizeof(output));
}

static bool base64_callback(const uint8_t *bytes, size_t length, void *context) {
    base64_context_t *base64 = (base64_context_t *)context;
    size_t offset = 0;

    while (offset < length) {
        while (base64->pending_length < 3 && offset < length) {
            base64->pending[base64->pending_length++] = bytes[offset++];
        }
        if (base64->pending_length == 3) {
            if (!base64_emit_triplet(base64->pending)) {
                return false;
            }
            base64->pending_length = 0;
        }
    }
    return true;
}

static bool base64_finish(base64_context_t *base64) {
    if (base64->pending_length == 0) {
        return true;
    }

    const uint8_t first = base64->pending[0];
    char output[4];
    output[0] = base64_alphabet[first >> 2];

    if (base64->pending_length == 1) {
        output[1] = base64_alphabet[(first & 0x03) << 4];
        output[2] = '=';
        output[3] = '=';
    } else {
        const uint8_t second = base64->pending[1];
        output[1] = base64_alphabet[((first & 0x03) << 4) | (second >> 4)];
        output[2] = base64_alphabet[(second & 0x0f) << 2];
        output[3] = '=';
    }
    base64->pending_length = 0;
    return keyboard_send_ascii((const uint8_t *)output, sizeof(output));
}

typedef struct {
    bool last_was_newline;
} direct_context_t;

static bool direct_callback(const uint8_t *bytes, size_t length, void *context) {
    direct_context_t *direct = (direct_context_t *)context;
    if (!keyboard_send_ascii(bytes, length)) {
        return false;
    }
    if (length != 0) {
        const uint8_t last = bytes[length - 1];
        direct->last_was_newline = last == '\n' || last == '\r';
    }
    return true;
}

static bool base64_file(const volume_file_t *file) {
    base64_context_t context = {0};
    if (!volume_iterate_file(file, base64_callback, &context)) {
        return false;
    }
    return base64_finish(&context);
}

bool file_output_all(void) {
    static volume_file_t files[KBD_MAX_FILES];
    const size_t count = volume_list_files(files, KBD_MAX_FILES);
    if (count == 0) {
        return false;
    }

    for (size_t i = 0; i < count; ++i) {
        if (!keyboard_send_filename(files[i].name)) {
            return false;
        }
        if (!keyboard_send_ascii_byte('\n')) {
            return false;
        }

        const file_output_kind_t kind = file_output_classify(&files[i]);
        bool ended_with_newline = false;
        if (kind == FILE_OUTPUT_ASCII) {
            direct_context_t context = {0};
            if (!volume_iterate_file(&files[i], direct_callback, &context)) {
                return false;
            }
            ended_with_newline = context.last_was_newline;
        } else {
            if (!base64_file(&files[i])) {
                return false;
            }
        }

        if (i + 1 < count && !ended_with_newline) {
            if (!keyboard_send_ascii_byte('\n')) {
                return false;
            }
        }
    }
    return true;
}
