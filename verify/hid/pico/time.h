#pragma once
#include <stdbool.h>
#include <stdint.h>
typedef uint64_t absolute_time_t;
extern uint64_t mock_us;
static inline absolute_time_t get_absolute_time(void) { return mock_us; }
static inline uint32_t to_ms_since_boot(absolute_time_t t) { return t / 1000u; }
static inline absolute_time_t make_timeout_time_us(uint64_t us) { return mock_us + us; }
static inline absolute_time_t make_timeout_time_ms(uint64_t ms) { return mock_us + ms * 1000u; }
static inline bool time_reached(absolute_time_t t) { return mock_us >= t; }
static inline uint64_t time_us_64(void) { return mock_us; }
