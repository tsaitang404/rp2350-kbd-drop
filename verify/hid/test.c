#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "keyboard.h"
#include "tusb.h"
void test_led_status(void);
static unsigned calls;
static bool accepted=true;
bool tud_hid_n_ready(uint8_t instance) { return instance==0; }
bool tud_hid_n_keyboard_report(uint8_t instance, uint8_t id,
                               uint8_t modifier, const uint8_t keycode[6]) {
    uint8_t reply[9]={0};
    assert(instance==0 && id==0);
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_INPUT,reply,9)==8);
    assert(reply[0]==modifier && reply[1]==0 && !memcmp(reply+2,keycode,6));
    assert(reply[8]==0);
    if(calls==0) assert(keycode[0]==HID_KEY_A && modifier==KEYBOARD_MODIFIER_LEFTSHIFT);
    if(calls%2==1) assert(!memcmp(reply,(uint8_t[8]){0},8));
    ++calls;
    return accepted;
}
int main(void) {
    assert(keyboard_init());
    uint8_t reply[9]={0}, led=3;
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_INPUT,reply,8)==8);
    assert(!memcmp(reply,(uint8_t[8]){0},8));
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_INPUT,reply,3)==3);
    assert(tud_hid_get_report_cb(1,0,HID_REPORT_TYPE_INPUT,reply,8)==0);
    assert(tud_hid_get_report_cb(0,1,HID_REPORT_TYPE_INPUT,reply,8)==0);
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_FEATURE,reply,8)==0);
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,reply,0)==0);
    tud_hid_set_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,&led,1);
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,reply,8)==1 && reply[0]==3);
    led=5;
    tud_hid_set_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,&led,0);
    tud_hid_set_report_cb(0,1,HID_REPORT_TYPE_OUTPUT,&led,1);
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_OUTPUT,reply,8)==1 && reply[0]==3);
    assert(keyboard_send_ascii((const uint8_t*)"A\r\n",3));
    assert(calls==4);
    test_led_status();
    assert(calls==504);
    accepted=false;
    assert(!keyboard_send_ascii_byte('b'));
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_INPUT,reply,8)==8);
    assert(!memcmp(reply,(uint8_t[8]){0},8));
    puts("Mock HID input, short reads, LED output, invalid requests, CRLF and send failure passed");
}
