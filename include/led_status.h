#ifndef LED_STATUS_H
#define LED_STATUS_H

typedef enum {
    LED_STATE_KEYBOARD,
    LED_STATE_STORAGE,
    LED_STATE_SENDING,
    LED_STATE_ERROR,
    LED_STATE_DONE,
    LED_STATE_COUNTDOWN,
    LED_STATE_WRITING,
} led_state_t;

void led_status_init(void);
void led_status_set(led_state_t state);
void led_status_storage_write(void);
void led_status_task(void);

#endif
