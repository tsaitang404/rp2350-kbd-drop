#pragma once
#include "class/hid/hid.h"
#include "class/hid/hid_device.h"
void tud_task_ext(uint32_t timeout_ms, bool in_isr);
bool tud_ready(void);
