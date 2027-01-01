#include <stdint.h>
#include <assert.h>
extern int interrupts_disabled;
static inline uint32_t save_and_disable_interrupts(void) {
    assert(!interrupts_disabled);
    interrupts_disabled=1;
    return 0;
}
static inline void restore_interrupts(uint32_t old) {
    assert(interrupts_disabled && old==0);
    interrupts_disabled=0;
}
