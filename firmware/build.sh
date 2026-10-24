#!/bin/sh
# Run the host tests, then compile the sketch for the XIAO nRF52840 and the XIAO nRF52840 Sense.
# ARDUINO_CLI overrides the arduino-cli path; ARDUINO_CLI_CONFIG passes --config-file.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
ARDUINO_CLI=${ARDUINO_CLI:-"/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"}
cli() {
  "$ARDUINO_CLI" ${ARDUINO_CLI_CONFIG:+--config-file "$ARDUINO_CLI_CONFIG"} "$@"
}
# test_visfile is the only test of the flash file code on the core's real LittleFS, so a build
# must run it: take the core's lfs source from arduino-cli's data directory unless LFS_SRC is set.
if [ -z "${LFS_SRC:-}" ]; then
  data=$(cli config get directories.data)
  LFS_SRC="$data/packages/Seeeduino/hardware/nrf52/1.1.13/libraries/Adafruit_LittleFS/src/littlefs"
  export LFS_SRC
fi
if [ ! -f "$LFS_SRC/lfs.c" ]; then
  echo "build.sh: no LittleFS source at $LFS_SRC; install Seeed nRF52 Boards 1.1.13 or set LFS_SRC"
  exit 1
fi
"$here/run_tests.sh"
# The radio driver, pinned (the first install needs the network).
if ! cli lib list RadioLib | grep -q '^RadioLib  *7\.7\.1 '; then
  cli lib install RadioLib@7.7.1
fi
for fqbn in Seeeduino:nrf52:xiaonRF52840 Seeeduino:nrf52:xiaonRF52840Sense; do
  echo "== $fqbn"
  cli compile --fqbn "$fqbn" --warnings all "$here/little_free_library"
done
