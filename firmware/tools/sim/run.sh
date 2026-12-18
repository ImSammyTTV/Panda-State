#!/bin/bash
# run.sh <flash image> <seconds>: starts the emulated ESP32-C3 on that storage, lets it run, and stops it.
# What it printed on its serial port is left in <flash image>.uart. SIM_QEMU is the folder the emulator was unpacked
# into (Espressif's build of QEMU, qemu-riscv32-softmmu); a library it needs may be put in SIM_QEMU/deb.
Q=${SIM_QEMU:-$HOME/qemu-esp}
export LD_LIBRARY_PATH=$Q/deb/usr/lib/aarch64-linux-gnu:$LD_LIBRARY_PATH
F=$1; T=${2:-8}; rm -f $F.uart
( sleep $T; echo quit ) | timeout $((T+20)) $Q/qemu/bin/qemu-system-riscv32 -machine esp32c3 -display none -drive file=$F,if=mtd,format=raw -global driver=timer.esp32c3.timg,property=wdt_disable,value=true -serial file:$F.uart -monitor stdio > $F.mon 2>&1
