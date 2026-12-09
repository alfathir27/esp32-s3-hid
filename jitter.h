// jitter.h — human-like movement generator, shared by the ESP32 firmware and
// the host test harness. Kept free of Arduino/HID calls so it can be compiled
// and exercised with plain g++ on a Linux box.
//
// Design notes:
//   * Intervals are Gaussian, not fixed. A constant period has zero variance,
//     which is the single easiest thing for behavioural analysis to spot.
//   * Magnitude is drawn from three bands: mostly tiny drift, sometimes medium
//     travel, rarely a larger reposition. Real hands do this.
//   * Direction is drawn per axis independently, so the path is not a straight
//     diagonal (what naive bots produce).
//   * RNG is xorshift32 — no libc rand(), no <random>, deterministic per seed,
//     tiny on an MCU.
#pragma once

#include <stdint.h>
#include <math.h>

namespace jitter {

struct Config {
    float    interval_s = 45.0f;  // mean seconds between movements
    float    jitter     = 0.60f;  // stddev as a fraction of interval_s
    float    min_gap_s  = 5.0f;   // never fire faster than this
    bool     keys       = true;   // occasionally tap a modifier
    bool     clicks     = false;  // occasionally left-click
    float    key_prob   = 0.22f;
    float    click_prob = 0.04f;
};

class Generator {
public:
    void begin(uint32_t seed) {
        state_ = seed ? seed : 0x9E3779B9u;
        // discard the first few outputs; xorshift needs a moment to mix
        for (int i = 0; i < 8; ++i) next_u32();
    }

    // Seconds to wait before the next movement. Clamped at min_gap_s.
    float next_gap(const Config& c) {
        // Box-Muller: two uniforms -> standard normal
        float u1 = uniform_open();
        float u2 = uniform_open();
        float z  = sqrtf(-2.0f * logf(u1)) * cosf(6.28318530718f * u2);
        float gap = c.interval_s + z * (c.interval_s * c.jitter);
        if (gap < c.min_gap_s) gap = c.min_gap_s;
        // hard ceiling so a bad tail draw cannot park it for an hour
        float cap = c.interval_s * (1.0f + 4.0f * c.jitter);
        if (gap > cap) gap = cap;
        return gap;
    }

    // One plausible pointer step. Never returns (0,0).
    void next_move(int16_t& dx, int16_t& dy) {
        float r = uniform01();
        int16_t mag;
        if (r < 0.85f)      mag = (int16_t)range(1, 3);    // drift
        else if (r < 0.95f) mag = (int16_t)range(4, 12);   // travel
        else                mag = (int16_t)range(13, 40);  // reposition

        // 70% chance of horizontal component, else vertical only
        if (uniform01() < 0.70f) {
            dx = (int16_t)(range(0, 1) ? mag : -mag);
        } else {
            dx = 0;
        }
        // independent small vertical, 50% of the time
        if (uniform01() < 0.50f) {
            int16_t m2 = (int16_t)range(1, (mag > 3 ? 3 : 2));
            dy = (int16_t)(range(0, 1) ? m2 : -m2);
        } else {
            dy = 0;
        }
        if (dx == 0 && dy == 0) {
            dx = (int16_t)(range(0, 1) ? 2 : -2);
        }
    }

    bool wants_key(const Config& c) { return uniform01() < c.key_prob; }
    bool wants_click(const Config& c) { return c.clicks && uniform01() < c.click_prob; }

    // Harmless modifiers: 0xE1 LShift, 0xE0 LCtrl, 0xE2 LAlt (USB HID codes).
    uint8_t next_key() {
        static const uint8_t k[3] = {0xE1, 0xE0, 0xE2};
        return k[range(0, 2)];
    }

    uint32_t next_u32() {
        uint32_t x = state_;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        state_ = x;
        return x;
    }

    float uniform01() { return (next_u32() >> 8) * (1.0f / 16777216.0f); }

    // open interval (0,1), safe for log()
    float uniform_open() {
        float v = uniform01();
        if (v <= 1e-7f) v = 1e-7f;
        if (v >= 1.0f)  v = 0.9999999f;
        return v;
    }

    int32_t range(int32_t lo, int32_t hi) {
        if (hi <= lo) return lo;
        return lo + (int32_t)(next_u32() % (uint32_t)(hi - lo + 1));
    }

private:
    uint32_t state_ = 0x9E3779B9u;
};

}  // namespace jitter
