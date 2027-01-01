#include <assert.h>
#include <string.h>
#include <stdio.h>
#include "keyboard.h"
#include "kbd_config.h"
#include "pico/time.h"
#include "tusb.h"
void test_led_status(void);
static unsigned calls, presses, stall_ms;
static bool busy, offline, accepted=true;
static uint8_t pending[8];
static uint64_t complete_at, offline_at;
static enum { NORMAL, FAIL_DOWN, FAIL_UP, SHORT, LOST } fault;
static bool check_key;
static uint8_t expected_code, expected_modifier;

bool tud_ready(void) { return !offline; }
bool tud_hid_n_ready(uint8_t instance) { return instance==0 && !busy && tud_ready(); }
void tud_task_ext(uint32_t timeout_ms, bool in_isr) {
    assert(timeout_ms == 0 && !in_isr);
    mock_us += 10;
    if (offline_at && mock_us >= offline_at) offline = true;
    if (!busy || mock_us < complete_at || fault == LOST) return;
    busy = false;
    if ((fault == FAIL_DOWN && pending[2]) || (fault == FAIL_UP && !pending[2])) {
        fault = NORMAL;
        tud_hid_report_failed_cb(0,HID_REPORT_TYPE_INPUT,pending,0);
    } else {
        const bool short_report = fault == SHORT;
        if (short_report) fault = NORMAL;
        tud_hid_report_complete_cb(0,pending,short_report ? 7 : 8);
    }
}

bool tud_hid_n_keyboard_report(uint8_t instance, uint8_t id,
                               uint8_t modifier, const uint8_t keycode[6]) {
    uint8_t reply[9]={0};
    assert(instance==0 && id==0 && !busy && !offline);
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_INPUT,reply,9)==8);
    assert(reply[0]==modifier && reply[1]==0 && !memcmp(reply+2,keycode,6));
    assert(reply[8]==0);
    if(calls==0) assert(keycode[0]==HID_KEY_A && modifier==KEYBOARD_MODIFIER_LEFTSHIFT);
    if (!accepted) return false;
    if (keycode[0]) {
        ++presses;
        if (check_key) assert(keycode[0]==expected_code && modifier==expected_modifier);
    } else {
        assert(!memcmp(reply,(uint8_t[8]){0},8));
    }
    memcpy(pending,reply,8);
    // The host polls once per millisecond. Never allow two reports in flight.
    busy=true;
    complete_at=(mock_us/1000u + 1u + stall_ms)*1000u;
    stall_ms=0;
    ++calls;
    return true;
}

static void check_rate(unsigned speed) {
    const uint8_t sample[] = "aaAA11!!__+/=\t\n";
    const uint8_t codes[] = {HID_KEY_A,HID_KEY_A,HID_KEY_A,HID_KEY_A,
        HID_KEY_1,HID_KEY_1,HID_KEY_1,HID_KEY_1,HID_KEY_MINUS,HID_KEY_MINUS,
        HID_KEY_EQUAL,HID_KEY_SLASH,HID_KEY_EQUAL,HID_KEY_TAB,HID_KEY_ENTER};
    const char shifts[] = "001100111110000";
    assert(sizeof(sample)==sizeof(codes)+1 && sizeof(sample)==sizeof(shifts));
    keyboard_init(speed);
    unsigned reports=calls, downs=presses;
    uint64_t start=mock_us;
    const unsigned chars=speed*30u;
    check_key=true;
    for (unsigned i=0;i<chars;++i) {
        unsigned j=i%sizeof(codes);
        expected_code=codes[j];
        expected_modifier=shifts[j]=='1' ? KEYBOARD_MODIFIER_LEFTSHIFT : 0;
        assert(keyboard_send_ascii_byte(sample[j]));
        assert(!busy && !pending[2] && presses-downs==i+1 && calls-reports==2*(i+1));
    }
    check_key=false;
    assert(mock_us-start==30000000u);
    printf("%u chars/s: %u characters with matching presses and releases in 30 simulated seconds\n",speed,chars);
}

static void check_pause(void) {
    keyboard_init(400);
    assert(keyboard_send_ascii_byte('\n'));
    assert(!busy && !pending[2]);
    const unsigned reports = calls;
    uint64_t start = mock_us;
    assert(keyboard_pause_ms(0) && mock_us == start);
    assert(keyboard_pause_ms(20));
    assert(mock_us - start == 20000 && calls == reports);
    assert(keyboard_send_ascii_byte('A'));
    assert(mock_us - start == 22500 && calls == reports + 2);
    start = mock_us;
    offline_at = start + 5000;
    assert(!keyboard_pause_ms(20));
    assert(mock_us == offline_at && calls == reports + 2);
    offline_at = 0;
    offline = false;
    puts("Line pause with keys released, paced resume and USB disconnect passed");
}

static void check_failures(void) {
    keyboard_init(400);
    stall_ms=65;
    assert(keyboard_send_ascii_byte('b'));
    uint64_t start=mock_us;
    assert(keyboard_send_ascii_byte('b'));
    assert(mock_us-start==2500); // No catch-up burst after host backpressure.
    for (int i=FAIL_DOWN;i<=SHORT;++i) {
        unsigned before=presses;
        fault=i;
        assert(!keyboard_send_ascii_byte('b'));
        assert(presses==before+1 && !busy && !pending[2]);
    }
    offline=true;
    assert(!keyboard_send_ascii_byte('x'));
    offline=false;
    fault=LOST;
    start=mock_us;
    assert(!keyboard_send_ascii_byte('x'));
    assert(mock_us-start==10000000u);
}
int main(void) {
    keyboard_init(KBD_DEFAULT_SPEED);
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
    assert(calls==804);
    check_rate(250);
    check_rate(400);
    check_rate(450);
    check_rate(500);
    check_pause();
    accepted=false;
    assert(!keyboard_send_ascii_byte('b'));
    assert(tud_hid_get_report_cb(0,0,HID_REPORT_TYPE_INPUT,reply,8)==8);
    assert(!memcmp(reply,(uint8_t[8]){0},8));
    accepted=true;
    check_failures();
    puts("Mock HID input, short reads, LED output, invalid requests, CRLF and send failure passed");
}
