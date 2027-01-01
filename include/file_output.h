#ifndef FILE_OUTPUT_H
#define FILE_OUTPUT_H

#include <stdbool.h>

#include "flash_volume.h"
#include "typing_config.h"

typedef enum {
    FILE_OUTPUT_ASCII = 0,
    FILE_OUTPUT_BASE64 = 1,
} file_output_kind_t;

bool file_output_all(const typing_config_t *config);

#endif
