#!/usr/bin/env bash
# Read the stock firmware off the printer board's ATmega1284P through its
# J3 ISP header, using the ESP32-C3 programmer in ../esp32c3-avrisp.
# (The board had no serial bootloader, so plain USB couldn't read it.)
# Wiring, including the RESET jumper this board needs: see the header of
# ../esp32c3-avrisp/esp32c3-avrisp.ino
#
# The dumps it writes are the stock firmware and are git-ignored: kept
# locally as a backup, not ours to publish.
#
# Usage: ./dump.sh [programmer-port]      (default /dev/ttyACM0)
#
# Saves flash, EEPROM and fuse/lock bytes next to this script, then reads the
# flash a second time and compares, so a flaky link can't give a bad copy.
# Reading never writes to the target.
set -euo pipefail

PORT=${1:-/dev/ttyACM0}
DIR=$(cd "$(dirname "$0")" && pwd)
AVRDUDE=${AVRDUDE:-$HOME/.local/bin/avrdude}
STAMP=$(date +%Y%m%d-%H%M%S)

run() { "$AVRDUDE" -p m1284p -c stk500v1 -P "$PORT" -b 115200 "$@"; }

echo "== Checking the chip answers (signature should be 1E 97 05)"
run -U lfuse:r:-:h -U hfuse:r:-:h -U efuse:r:-:h -U lock:r:-:h 2>&1 | tee "$DIR/fuses-$STAMP.txt"

LOCK=$(grep -oE '^0x[0-9a-fA-F]+$' "$DIR/fuses-$STAMP.txt" | tail -1 || true)
echo "== Lock byte: ${LOCK:-unknown}"
if [ -n "$LOCK" ] && [ $(( LOCK & 0x03 )) -ne 3 ]; then
  echo "!! Lock bits LB1/LB2 are set: the chip is read-protected and the flash will read back as junk."
  echo "!! Carrying on anyway so we can see what comes out."
fi

run -U flash:r:"$DIR/flash-$STAMP.hex":i
run -U flash:r:"$DIR/flash-$STAMP.bin":r
run -U eeprom:r:"$DIR/eeprom-$STAMP.hex":i

echo "== Second read to check the copy"
run -U flash:r:"$DIR/verify-$STAMP.bin":r
if cmp -s "$DIR/flash-$STAMP.bin" "$DIR/verify-$STAMP.bin"; then
  rm "$DIR/verify-$STAMP.bin"
  echo "== Both reads match. Saved:"
  ls -l "$DIR"/*-"$STAMP".*
  sha256sum "$DIR/flash-$STAMP.bin"
  echo "== Strings check (should show Marlin text if the read is genuine):"
  strings -n 8 "$DIR/flash-$STAMP.bin" | grep -m5 -iE 'marlin|extruder|echo' || echo "(none found)"
else
  echo "!! The two reads differ - do NOT erase the board yet."; exit 1
fi
