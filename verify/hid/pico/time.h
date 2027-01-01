#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef uint64_t absolute_time_t;
static inline absolute_time_t make_timeout_time_us(uint64_t us) { return us; }
static inline absolute_time_t make_timeout_time_ms(uint64_t ms) { return ms*1000; }
static inline bool time_reached(absolute_time_t t) { (void)t; return true; }
