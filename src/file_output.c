#include "file_output.h"

#include <string.h>

#include "kbd_config.h"
#include "keyboard.h"
#include "pico/sha256.h"

typedef struct {
    uint8_t header[32];
    size_t header_length;
    bool keyboard_ascii;
    pico_sha256_state_t sha;
    size_t bytes_read;
} inspect_context_t;

static bool keyboard_ascii_byte(uint8_t byte) {
    return (byte >= 0x20 && byte <= 0x7e) ||
           byte == '\t' || byte == '\r' || byte == '\n';
}

static bool inspect_callback(const uint8_t *bytes, size_t length, void *context) {
    inspect_context_t *inspect = (inspect_context_t *)context;
    // Hash the original bytes in the same pass as classification, including
    // every sector after a known binary signature. The buffer is reused.
    keyboard_service();
    pico_sha256_update_blocking(&inspect->sha, bytes, length);
    inspect->bytes_read += length;
    const size_t room = sizeof(inspect->header) - inspect->header_length;
    const size_t take = length < room ? length : room;
    if (take) {
        memcpy(inspect->header + inspect->header_length, bytes, take);
        inspect->header_length += take;
    }
    for (size_t i = 0; inspect->keyboard_ascii && i < length; ++i) {
        if (!keyboard_ascii_byte(bytes[i])) {
            inspect->keyboard_ascii = false;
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

static bool inspect_file(const volume_file_t *file, file_output_kind_t *kind,
                         sha256_result_t *digest) {
    inspect_context_t inspect = {.keyboard_ascii = true};
    if (pico_sha256_try_start(&inspect.sha, SHA256_BIG_ENDIAN, false) != PICO_OK) {
        return false;
    }
    if (!volume_iterate_file(file, inspect_callback, &inspect) ||
        inspect.bytes_read != file->size) {
        pico_sha256_finish(&inspect.sha, NULL);
        return false;
    }
    pico_sha256_finish(&inspect.sha, digest);
    const bool binary = known_binary_header(inspect.header, inspect.header_length);
    *kind = inspect.keyboard_ascii && !binary ? FILE_OUTPUT_ASCII : FILE_OUTPUT_BASE64;
    return true;
}

static bool send_digest(const sha256_result_t *digest) {
    static const char hex[] = "0123456789abcdef";
    uint8_t line[2 * SHA256_RESULT_BYTES];
    for (size_t i = 0; i < SHA256_RESULT_BYTES; ++i) {
        line[2 * i] = hex[digest->bytes[i] >> 4];
        line[2 * i + 1] = hex[digest->bytes[i] & 0x0f];
    }
    return keyboard_send_ascii(line, sizeof(line));
}

typedef struct {
    uint8_t pending[3];
    size_t pending_length;
    uint32_t column;
    const typing_config_t *config;
} base64_context_t;

static const char base64_alphabet[] =
    "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static bool base64_emit(base64_context_t *base64) {
    // Wrap *before* the next quartet, including a padded one. An exact
    // multiple of the line length must not append a final Enter or pause.
    const uint32_t width = base64->config->base64_line_length;
    if (width && base64->column == width) {
        if (!keyboard_send_ascii_byte('\n') ||
            !keyboard_pause_ms(base64->config->base64_line_delay_ms)) {
            return false;
        }
        base64->column = 0;
    }

    const size_t n = base64->pending_length;
    const uint8_t a = base64->pending[0];
    const uint8_t b = n > 1 ? base64->pending[1] : 0;
    const uint8_t c = n > 2 ? base64->pending[2] : 0;
    const char output[4] = {
        base64_alphabet[a >> 2],
        base64_alphabet[((a & 0x03) << 4) | (b >> 4)],
        n > 1 ? base64_alphabet[((b & 0x0f) << 2) | (c >> 6)] : '=',
        n > 2 ? base64_alphabet[c & 0x3f] : '=',
    };
    base64->column += sizeof(output);
    base64->pending_length = 0;
    return keyboard_send_ascii((const uint8_t *)output, sizeof(output));
}

static bool base64_callback(const uint8_t *bytes, size_t length, void *context) {
    base64_context_t *base64 = (base64_context_t *)context;
    size_t offset = 0;

    while (offset < length) {
        while (base64->pending_length < 3 && offset < length) {
            base64->pending[base64->pending_length++] = bytes[offset++];
        }
        if (base64->pending_length == 3 && !base64_emit(base64)) {
            return false;
        }
    }
    return true;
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

static bool base64_file(const volume_file_t *file, const typing_config_t *config) {
    base64_context_t context = {.config = config};
    if (!volume_iterate_file(file, base64_callback, &context)) {
        return false;
    }
    return !context.pending_length || base64_emit(&context);
}

bool file_output_all(const typing_config_t *config) {
    static volume_file_t files[KBD_MAX_FILES];
    const size_t count = volume_list_files(files, KBD_MAX_FILES);
    if (count == 0) {
        return false;
    }

    for (size_t i = 0; i < count; ++i) {
        file_output_kind_t kind;
        sha256_result_t digest;
        if (!inspect_file(&files[i], &kind, &digest) ||
            !keyboard_send_filename(files[i].name) || !keyboard_send_ascii_byte('\n') ||
            !send_digest(&digest) || !keyboard_send_ascii_byte('\n')) {
            return false;
        }
        if (!files[i].size) continue;

        bool ended_with_newline = false;
        if (kind == FILE_OUTPUT_ASCII) {
            direct_context_t context = {0};
            if (!volume_iterate_file(&files[i], direct_callback, &context)) {
                return false;
            }
            ended_with_newline = context.last_was_newline;
        } else {
            if (!base64_file(&files[i], config)) {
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
