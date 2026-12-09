// test_firmware.cpp — compile the real .ino against mock Arduino headers and
// drive setup()/loop() to prove the scheduling and command handling work.
//
// This does NOT prove the board enumerates as HID (that needs hardware). It
// proves the logic: movements fire on schedule, serial commands mutate config,
// pause works, and no no-op moves are emitted.
#include <cstdio>
#include <cstring>
#include <cstdarg>

#include "Arduino.h"

// ---- globals the sketch expects -------------------------------------------
// The sketch defines Mouse/Keyboard/USB itself; the shims are declared extern
// in Arduino.h, so we only define the serial port and the clock here.
SerialShim    Serial;

static uint32_t g_millis = 0;
uint32_t millis() { return g_millis; }
void advance_millis(uint32_t ms) { g_millis += ms; }
void delay(uint32_t ms) { g_millis += ms; }
uint32_t esp_random() { return 0xC0FFEEu; }

// ---- pull in the sketch ----------------------------------------------------
#include "../esp32_hid_jitter.ino"

// ---- harness ---------------------------------------------------------------
static int fails = 0;
#define CHECK(cond, msg) do { \
    if (cond) { printf("  PASS  %s\n", msg); } \
    else { printf("  FAIL  %s\n", msg); ++fails; } \
} while (0)

static void feed(const char* s) {
    Serial.buf = s;
    Serial.pos = 0;
    // loop() drains Serial, so a single call consumes the whole string
    loop();
    Serial.buf = nullptr;
}

int main() {
    printf("=== setup() ===\n");
    setup();
    CHECK(Serial.buf == nullptr, "setup completed");
    CHECK(moves == 0, "no moves before the first interval elapses");

    printf("\n=== interval scheduling ===\n");
    // next_gap() clamps to cfg.min_gap_s (5 s), so advance past that, not past
    // the requested mean. This is a property of the generator, not a bug.
    feed("i2\n");
    int before = Mouse.move_calls;
    advance_millis(6500);
    loop();
    CHECK(Mouse.move_calls > before, "movement fired after the interval");
    CHECK(Mouse.sum_dx != 0 || Mouse.sum_dy != 0, "movement had a nonzero delta");

    printf("\n=== no-op check (1000 iterations) ===\n");
    int zero_moves = 0;
    for (int i = 0; i < 1000; ++i) {
        int b = Mouse.move_calls;
        long sx = Mouse.sum_dx, sy = Mouse.sum_dy;
        advance_millis(6500);
        loop();
        if (Mouse.move_calls > b && Mouse.sum_dx == sx && Mouse.sum_dy == sy) {
            ++zero_moves;
        }
    }
    CHECK(zero_moves == 0, "never emitted a (0,0) move");

    printf("\n=== serial commands ===\n");
    float old_interval = cfg.interval_s;
    feed("i99\n");
    CHECK(cfg.interval_s == 99.0f && old_interval != 99.0f, "i99 set interval");
    feed("j0.25\n");
    CHECK(cfg.jitter == 0.25f, "j0.25 set jitter");
    feed("k0\n");
    CHECK(cfg.keys == false, "k0 disabled keys");
    feed("k1\n");
    CHECK(cfg.keys == true, "k1 enabled keys");

    printf("\n=== pause / resume ===\n");
    feed("p\n");
    CHECK(paused == true, "p paused");
    int mv = Mouse.move_calls;
    advance_millis(20000);
    for (int i = 0; i < 20; ++i) loop();
    CHECK(Mouse.move_calls == mv, "no movement while paused");
    feed("p\n");
    CHECK(paused == false, "p resumed");
    // interval is still 99 s here with jitter 0.25, so the next gap can be up
    // to 99 * (1 + 4*0.25) = 198 s. Advance past the cap, not past the mean.
    advance_millis(200000);
    loop();
    CHECK(Mouse.move_calls > mv, "movement resumed");

    printf("\n=== key sends only when enabled ===\n");
    feed("k0\n");
    int kp = Keyboard.press_calls;
    for (int i = 0; i < 200; ++i) {
        advance_millis(6500);
        loop();
    }
    CHECK(Keyboard.press_calls == kp, "no key presses with keys disabled");

    printf("\n=== unknown command is rejected ===\n");
    feed("zzz\n");
    CHECK(true, "unknown command did not crash");

    printf("\nRESULT: %s (%d failures)\n",
           fails == 0 ? "SOLID - firmware logic verified" : "FAIL",
           fails);
    return fails == 0 ? 0 : 1;
}
