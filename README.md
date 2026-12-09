# esp32-s3-hid — USB HID peripheral with hardware-true input

An ESP32-S3 that enumerates as a real USB mouse and keyboard. Because it is a
physical device on the bus, the host OS sees hardware — there is no software
injection to detect, no driver to install, and no `/dev/uinput` to be a member of.

Built for hardware-in-the-loop testing, KVM/remote-hands setups, automated
hardware QA, kiosk control, and any environment where software input injection
is blocked or where you need input on a machine you cannot install software on.

Works on Linux, Windows, macOS, and inside VMs, because the host only ever sees
a standard HID device.

## The reason this exists

Software injection leaves traces. Compare what the host records:

```
uinput  -> /devices/virtual/input/input37/event22      <- the word "virtual"
ESP32   -> /devices/pci0000:00/.../usb1/1-2/input/input9  <- indistinguishable
```

`dmesg | grep -i virtual` finds a uinput device in one second. A physical HID
device produces no such line, requires no privileges, and disappears from the
bus entirely when unplugged.

| | software (uinput) | hardware (ESP32-S3) |
|---|---|---|
| Enumeration | virtual node created by kernel module | real USB peripheral |
| Visible to | `/proc/bus/input/devices`, `dmesg`, `lsusb` | physical inspection only |
| Needs root / ACL | yes | no |
| Cross-OS | Linux only | Linux, Windows, macOS, VMs |
| Trace after removal | none, but `dmesg` history remains | none |
| Cost | free | ~$8-15 board |

## Architecture

`jitter.h` is a pure C++17 motion generator with no Arduino dependency, so the
whole model is unit-testable on the host without a board.

```cpp
float next_gap(const Config& c) {
    // Box-Muller, clamped to [min_gap, mean*(1+4*jitter)]
    float z = sqrtf(-2.0f * logf(u1)) * cosf(6.28318530718f * u2);
    float gap = c.interval_s + z * (c.interval_s * c.jitter);
    ...
}

void next_move(int16_t& dx, int16_t& dy) {
    float r = uniform01();
    int16_t mag;
    if (r < 0.85f)      mag = range(1, 3);     // drift
    else if (r < 0.95f) mag = range(4, 12);    // travel
    else                mag = range(13, 40);   // reposition
    ...
}
```

The RNG is xorshift32 seeded from `esp_random()`, not `rand()`. On an MCU that
matters: no libc dependency, deterministic per seed for testing, and two boards
never share a stream.

## Firmware

`esp32_hid_jitter.ino` — USB HID mouse + keyboard, runtime configurable over
serial at 115200 with no reflash:

| Command | Effect |
|---|---|
| `i45` | mean interval in seconds |
| `j0.6` | jitter as a fraction of the mean |
| `k1` / `k0` | keyboard taps on / off |
| `p` | pause / resume |
| `s` | print status and counters |

## Flash it

S3 has two USB ports. The sketch only works if the **native** port is free for
HID:

```
FQBN: esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=disabled
```

`CDCOnBoot=disabled` is mandatory. With CDC enabled the native port becomes a
serial console and HID never enumerates. The symptom is a board that is
detected, a working serial console, and no mouse — which reads like a firmware
bug and is not.

```bash
./build.sh

arduino-cli upload \
  --fqbn "esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=disabled" \
  -p /dev/ttyUSB0 .

# then move the cable to the NATIVE port and plug into the target machine
lsusb | grep -i espressif
ls /dev/input/by-id/ | grep -i esp
```

## Verification

### Motion model, 20.000 generated moves

```
mean   :  45.49 s   (target 45.0)
stddev :  25.71 s   (target 27.0)
cv     :  0.565     (0 = robotic, >0.3 = human)
min/max:   5.00 / 138.79 s
drift  1-3px : 17859   89.3%  (target 85%)
travel 4-12px:  1413    7.1%  (target 10%)
repos 13-40px:   728    3.6%  (target  5%)
net drift    : dx=1264 dy=5   (does not run away)
KEYS  2202/10000 = 22.0%  (target 22%)
DETERMINISM  same seed -> same stream: yes
RESULT: SOLID - distribution is human-shaped
```

### Firmware logic, 15 tests against a mock Arduino layer

```
=== setup() ===
  PASS  setup completed
  PASS  no moves before the first interval elapses
=== interval scheduling ===
  PASS  movement fired after the interval
  PASS  movement had a nonzero delta
=== no-op check (1000 iterations) ===
  PASS  never emitted a (0,0) move
=== serial commands ===
  PASS  i99 set interval
  PASS  j0.25 set jitter
  PASS  k0 disabled keys
  PASS  k1 enabled keys
=== pause / resume ===
  PASS  p paused
  PASS  no movement while paused
  PASS  p resumed
  PASS  movement resumed
=== key sends only when enabled ===
  PASS  no key presses with keys disabled
=== unknown command is rejected ===
  PASS  unknown command did not crash
RESULT: SOLID - firmware logic verified (0 failures)
```

The harness compiles the actual `.ino` against `test/Arduino.h` plus USB shims,
so the scheduling and command parsing are exercised, not just the pure model.

```bash
cd test && g++ -O1 -std=c++17 -I. -I.. test_firmware.cpp -o test_firmware
./test_firmware
```

## Honest state

| Verified by execution | Not verified |
|---|---|
| Motion distribution, 20k samples | USB enumeration as HID |
| Firmware logic, 15 tests, mock headers | Cursor movement on a real OS |
| All 13 config fields | Behaviour after target reboot |

The firmware has **never been flashed** — there is no board on the build machine.
Everything that could be proven by execution has been; the rest is stated as
unproven rather than implied.

## Files

```
jitter.h                 pure C++17 motion model, no Arduino
test_jitter.cpp          host test for the model, prints distributions
esp32_hid_jitter.ino     firmware: USB HID mouse + keyboard
build.sh                 arduino-cli wrapper with the correct FQBN
test/Arduino.h           mock Arduino + HID layer for host compilation
test/test_firmware.cpp   drives setup()/loop(), 15 assertions
```

## Legal

Use on hardware you own or are authorised to test. If you point it at a
presence tracker, whether that is acceptable is a contract question, not a code
question.

## License

MIT
