# The simulator

Runs the firmware on an emulated ESP32-C3, to check before a release the two
things one image for every board depends on:

- **which board it takes itself for**, given what is in the other slot (BTT's
  own firmware for each board, an earlier Panda State, or nothing that says);
- **what it then asks of the LED drivers**: the bytes for the strip and the pin
  they go out on, or the PWM channels, pins and duties, for a known picture
  under a few settings (reversed, another colour order, other strip lengths,
  the RGB Controller split in two).

The emulator has no LED hardware, so the lights themselves are not simulated:
the check is on what the firmware hands the drivers, which is as far as the
firmware's own part goes. Wi-Fi is not emulated either; the capture build stops
before it.

## What it needs

- Espressif's build of QEMU for RISC-V (`qemu-riscv32-softmmu`, from the
  releases of github.com/espressif/qemu), unpacked into `~/qemu-esp` (or
  `SIM_QEMU`).
- A bootloader image (`SIM_BOOTLOADER`; the first 32 KB of a bar's flash, or
  the one the build makes) and the partition table (`SIM_PARTITIONS`,
  `.pio/build/panda/partitions.bin`).
- BTT's stock images for the boards, for the other slot.

## Running it

Build the capture image, which prints every call to the LED drivers on the
serial port and is never released:

```sh
PLATFORMIO_BUILD_FLAGS="-DSIM_LIGHTS -Wl,--wrap=espShow -Wl,--wrap=ledcSetup -Wl,--wrap=ledcAttachPin -Wl,--wrap=ledcWrite -Wl,--wrap=pinMode -Wl,--wrap=digitalWrite" pio run
```

Then, in an empty folder, one start per board and one with nothing to go by,
and the comparison:

```sh
python3 lights.py one-p2      firmware.bin stock-p2.bin
python3 lights.py one-status  firmware.bin stock-status.bin
python3 lights.py one-lux     firmware.bin stock-lux.bin
python3 lights.py one-rgb     firmware.bin stock-rgb.bin
python3 lights.py one-unknown firmware.bin -
python3 compare.py
```

Without the emulator, `host.py` checks the second of the two on any computer
with a C++ compiler, for all eight boards: it compiles the drawing code as it
stands in `main.cpp` against a stand-in for the LED drivers, and leaves the
same `one-<board>.lights` files for `compare.py`:

```sh
python3 host.py ../../src/main.cpp && python3 compare.py
```

`compare.py` works out for itself what each case should send and checks the
captures against that, and against `reference/`: what the per-board builds of
0.7.32 asked of the drivers, captured the same way. With the board unknown it
expects no driver call at all. Each `.lights` file starts with the board the
firmware decided on and what told it.
