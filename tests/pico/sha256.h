#pragma once

// Host implementation of the SDK calls used by file_output.c. Only the
// host regression test adds tests/ to its include path.
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <openssl/evp.h>

#define SHA256_RESULT_BYTES 32
#define SHA256_BIG_ENDIAN 1
#define PICO_OK 0

typedef struct { EVP_MD_CTX *ctx; } pico_sha256_state_t;
typedef struct { uint8_t bytes[SHA256_RESULT_BYTES]; } sha256_result_t;

static inline int pico_sha256_try_start(pico_sha256_state_t *state, int order, bool dma) {
    if (order != SHA256_BIG_ENDIAN || dma) return -1;
    state->ctx = EVP_MD_CTX_new();
    if (state->ctx && EVP_DigestInit_ex(state->ctx, EVP_sha256(), NULL)) return PICO_OK;
    EVP_MD_CTX_free(state->ctx);
    return -1;
}

static inline void pico_sha256_update_blocking(pico_sha256_state_t *state,
                                                const uint8_t *data, size_t len) {
    if (!EVP_DigestUpdate(state->ctx, data, len)) abort();
}

static inline void pico_sha256_finish(pico_sha256_state_t *state, sha256_result_t *digest) {
    if (digest && !EVP_DigestFinal_ex(state->ctx, digest->bytes, NULL)) abort();
    EVP_MD_CTX_free(state->ctx);
}
