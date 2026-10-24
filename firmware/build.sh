#!/bin/sh
# Run the host tests, then compile the sketch for the XIAO nRF52840.
# ARDUINO_CLI overrides the arduino-cli path; ARDUINO_CLI_CONFIG passes --config-file.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
ARDUINO_CLI=${ARDUINO_CLI:-"/Applications/Arduino IDE.app/Contents/Resources/app/lib/backend/resources/arduino-cli"}
"$here/run_tests.sh"
"$ARDUINO_CLI" ${ARDUINO_CLI_CONFIG:+--config-file "$ARDUINO_CLI_CONFIG"} compile \
  --fqbn Seeeduino:nrf52:xiaonRF52840 --warnings all "$here/little_free_library"
