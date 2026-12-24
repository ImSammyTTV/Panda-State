#!/bin/bash
# run.sh <flash image> <seconds>: starts the emulated ESP32-C3 (SIM_CHIP=esp32: classic ESP32, from SIM_QEMU/xtensa) on
# that storage, lets it run, and stops it.
# What it printed on its serial port is left in <flash image>.uart. SIM_QEMU is the folder the emulator was unpacked
# into (Espressif's build of QEMU, qemu-riscv32-softmmu); a library it needs may be put in SIM_QEMU/deb.
Q=${SIM_QEMU:-$HOME/qemu-esp}
export LD_LIBRARY_PATH=$Q/deb/usr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH
F=$1; T=${2:-8}; rm -f $F.uart
M="$Q/qemu/bin/qemu-system-riscv32 -machine esp32c3 -global driver=timer.esp32c3.timg,property=wdt_disable,value=true"
[ "$SIM_CHIP" = esp32 ] && M="$Q/xtensa/qemu/bin/qemu-system-xtensa -machine esp32 -global driver=timer.esp32.timg,property=wdt_disable,value=true"
( sleep $T; echo quit ) | timeout $((T+20)) $M $SIM_ARGS -display none -drive file=$F,if=mtd,format=raw -serial file:$F.uart -monitor stdio > $F.mon 2>&1
