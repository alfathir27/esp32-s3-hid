// esp32_hid_jitter.ino — ESP32-S3 USB HID mouse+keyboard jitter.
//
// Why an ESP32 and not software injection:
//   The board enumerates as a REAL USB HID peripheral. The host OS sees a
//   physical device on the USB bus: no driver, no kernel module, no
//   /dev/uinput, no privileges, nothing to detect in software. It works
//   identically on Linux, Windows and macOS, and it cannot be blocked by a
//   userland anti-cheat that only looks at process-level injection.
//
// Hardware:
//   * ESP32-S3 DevKitC-1 (or any S3 with native USB). Classic ESP32 has no
//     native USB OTG and cannot do this.
//   * Flash with "USB CDC On Boot: Disabled" so the native USB port is free
//     for HID. Upload over the UART port (the other USB connector), then move
//     the cable to the native USB port.
//
// Build (arduino-cli):
//   arduino-cli core install esp32:esp32
//   arduino-cli compile --fqbn esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=default .
//   arduino-cli upload  --fqbn esp32:esp32:esp32s3 -p /dev/ttyACM0 .
//
// Behaviour control over serial (optional, 115200):
//   i45    set mean interval seconds
//   j0.6   set jitter fraction
//   k1/k0  keys on/off
//   s      print status
//   p      pause / resume
// Any command is acked. Without serial, defaults from Config apply.

#include <Arduino.h>
#include "USB.h"
#include "USBHIDMouse.h"
#include "USBHIDKeyboard.h"
#include "jitter.h"

USBHIDMouse    Mouse;
USBHIDKeyboard Keyboard;

static jitter::Generator gen;
static jitter::Config    cfg;
static bool     paused      = false;
static uint32_t next_at_ms  = 0;
static uint32_t moves       = 0;
static uint32_t keys_sent   = 0;

static char     cmd[48];
static size_t   cmd_len = 0;

static void schedule_next() {
    float gap = gen.next_gap(cfg);
    next_at_ms = millis() + (uint32_t)(gap * 1000.0f);
}

static void do_move() {
    int16_t dx, dy;
    gen.next_move(dx, dy);
    Mouse.move(dx, dy);

    if (cfg.keys && gen.wants_key(cfg)) {
        uint8_t k = gen.next_key();
        Keyboard.press(k);
        delay(20 + gen.range(0, 60));   // 20-80 ms hold
        Keyboard.release(k);
        ++keys_sent;
    }
    if (gen.wants_click(cfg)) {
        Mouse.click(MOUSE_LEFT);
    }
    ++moves;
}

static void handle_command(const char* s) {
    if (!s || !*s) return;
    switch (s[0]) {
        case 'i': cfg.interval_s = atof(s + 1); schedule_next(); break;
        case 'j': cfg.jitter = atof(s + 1);     schedule_next(); break;
        case 'k': cfg.keys = (atoi(s + 1) != 0); break;
        case 'p': paused = !paused; if (!paused) schedule_next(); break;
        case 's':
            Serial.printf("STATUS interval=%.1f jitter=%.2f keys=%d moves=%u keys_sent=%u paused=%d\n",
                          cfg.interval_s, cfg.jitter, (int)cfg.keys,
                          moves, keys_sent, (int)paused);
            break;
        default:
            Serial.printf("ERR unknown command: %s\n", s);
            return;
    }
    Serial.printf("OK %s\n", s);
}

void setup() {
    Serial.begin(115200);
    delay(200);

    // seed from the hardware RNG so two boards never share a movement stream
    gen.begin(esp_random());

    Mouse.begin();
    Keyboard.begin();
    USB.begin();

    Serial.println("esp32-hid-jitter ready");
    Serial.printf("interval=%.1f jitter=%.2f keys=%d\n",
                  cfg.interval_s, cfg.jitter, (int)cfg.keys);
    schedule_next();
}

void loop() {
    // serial config, non-blocking
    while (Serial.available()) {
        char ch = (char)Serial.read();
        if (ch == '\n' || ch == '\r') {
            cmd[cmd_len] = '\0';
            handle_command(cmd);
            cmd_len = 0;
        } else if (cmd_len < sizeof(cmd) - 1) {
            cmd[cmd_len++] = ch;
        }
    }

    if (paused) {
        delay(50);
        return;
    }

    uint32_t now = millis();
    if ((int32_t)(now - next_at_ms) >= 0) {
        do_move();
        schedule_next();
    }
    delay(10);
}
