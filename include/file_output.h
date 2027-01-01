#ifndef FILE_OUTPUT_H
#define FILE_OUTPUT_H

#include <stdbool.h>

#include "flash_volume.h"

typedef enum {
    FILE_OUTPUT_ASCII = 0,
    FILE_OUTPUT_BASE64 = 1,
} file_output_kind_t;

file_output_kind_t file_output_classify(const volume_file_t *file);
bool file_output_all(void);

#endif
