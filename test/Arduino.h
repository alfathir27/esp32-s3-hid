// Mock Arduino + ESP32 USB HID headers so esp32_hid_jitter.ino can be compiled
// and its logic exercised on a Linux host without hardware.
//
// This is a test scaffold, not a claim that the firmware is flashed. It proves:
//   * the sketch compiles as C++ (syntax, types, API shape)
//   * the scheduling loop actually fires movements
//   * serial commands mutate config correctly
#pragma once

#include <cstdint>
#include <cstdio>
#include <cstring>
#include <cstdlib>
#include <cmath>
#include <ctime>
#include <unistd.h>

// ---- Arduino core shims ----------------------------------------------------
struct SerialShim {
    const char* buf = nullptr;
    size_t pos = 0;
    void begin(unsigned long) {}
    int available() {
        return (buf && buf[pos]) ? 1 : 0;
    }
    int read() {
        return (buf && buf[pos]) ? buf[pos++] : -1;
    }
    void println(const char* s) { printf("%s\n", s); }
    void printf(const char* fmt, ...) {
        va_list ap;
        va_start(ap, fmt);
        vprintf(fmt, ap);
        va_end(ap);
    }
};
extern SerialShim Serial;

// millis() is driven by the harness so tests run faster than real time
uint32_t millis();
void     advance_millis(uint32_t ms);
void     delay(uint32_t ms);

uint32_t esp_random();

#define MOUSE_LEFT 1

// ---- USB HID shims ---------------------------------------------------------
struct MouseShim {
    int  move_calls = 0;
    int  click_calls = 0;
    long sum_dx = 0, sum_dy = 0;
    void begin() {}
    void move(int16_t dx, int16_t dy) {
        ++move_calls;
        sum_dx += dx;
        sum_dy += dy;
    }
    void click(int) { ++click_calls; }
};
struct KeyboardShim {
    int press_calls = 0;
    int release_calls = 0;
    void begin() {}
    void press(uint8_t) { ++press_calls; }
    void release(uint8_t) { ++release_calls; }
};
struct USBShim {
    void begin() {}
};

extern MouseShim    Mouse;
extern KeyboardShim Keyboard;
extern USBShim      USB;
#include <cstdarg>
using USBHIDMouse = MouseShim;
using USBHIDKeyboard = KeyboardShim;
