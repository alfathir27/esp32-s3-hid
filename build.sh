// build.sh — compile and flash the ESP32-S3 HID jitter.
//
// Requires arduino-cli and the esp32 core. Tested command shape for S3 with
// native USB. Read the notes at the bottom before flashing: the port you
// upload on and the port you run on are DIFFERENT.
set -euo pipefail

FQBN="${FQBN:-esp32:esp32:esp32s3:USBMode=default,CDCOnBoot=disabled}"
PORT="${PORT:-/dev/ttyACM0}"
SKETCH_DIR="$(cd "$(dirname "$0")" && pwd)"

echo "== checking toolchain =="
if ! command -v arduino-cli >/dev/null 2>&1; then
    echo "arduino-cli not found. install:"
    echo "  curl -fsSL https://raw.githubusercontent.com/arduino/arduino-cli/master/install.sh | sh"
    exit 1
fi
arduino-cli version

echo
echo "== ensuring esp32 core =="
arduino-cli core list | grep -q "esp32:esp32" || {
    arduino-cli config init --overwrite >/dev/null 2>&1 || true
    arduino-cli config add board_manager.additional_urls \
        https://espressif.github.io/arduino-esp32/package_esp32_index.json
    arduino-cli core update-index
    arduino-cli core install esp32:esp32
}

echo
echo "== compiling for $FQBN =="
arduino-cli compile --fqbn "$FQBN" "$SKETCH_DIR"

echo
echo "compiled OK."
echo
echo "NEXT STEPS (do not skip):"
echo "  1. Plug the UART port (usually /dev/ttyUSB0) and upload:"
echo "       arduino-cli upload --fqbn $FQBN -p /dev/ttyUSB0 $SKETCH_DIR"
echo "  2. UNPLUG the UART cable. Plug the NATIVE USB port into the target machine."
echo "  3. The board now enumerates as a boot mouse + keyboard:"
echo "       Linux  : lsusb | grep -i espressif ; ls /dev/input/by-id/*ESP*"
echo "       Windows: Device Manager > Mice and other pointing devices"
echo "  4. Optional serial control on the native port at 115200 baud:"
echo "       i45   mean interval seconds"
echo "       j0.6  jitter fraction"
echo "       k1/0  keys on/off"
echo "       p     pause/resume"
echo "       s     status"
echo
echo "If CDCOnBoot is left enabled, the native port is taken by the serial"
echo "console and HID will not enumerate. That is the #1 flashing mistake."
