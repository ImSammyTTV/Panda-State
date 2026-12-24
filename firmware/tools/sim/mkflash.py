"""mkflash.py <out> <app0 image> <app1 image or -> [settings store image]
A bar's 4 MB storage for the emulator: a bootloader, the partition table, blank settings, blank otadata (so the
bootloader starts app0), and whatever images are given for the two app slots. SIM_BOOTLOADER and SIM_PARTITIONS
name the first two: by default the bootloader read off a real bar and the table from the last build.
SIM_CHIP=esp32: a classic ESP32, whose bootloader sits 4 KB in. SIM_OWN="pin,kind,power": an owner's own board, by
number (the firmware's LS_ list; power 255 for none), for a light-capture build to save as its board."""
import os
import sys
out, app0, app1 = sys.argv[1], sys.argv[2], sys.argv[3]
nvs = sys.argv[4] if len(sys.argv) > 4 else None
flash = bytearray(b"\xff" * 0x400000)
def put(at, data, limit):
    assert len(data) <= limit, (hex(at), len(data), limit)
    flash[at:at + len(data)] = data
home = os.path.expanduser("~/panda-fw/")
put(0x1000 if os.environ.get("SIM_CHIP") == "esp32" else 0x0, open(os.environ.get("SIM_BOOTLOADER", home + "bootloader.bin"), "rb").read(), 0x7000 if os.environ.get("SIM_CHIP") == "esp32" else 0x8000)
if os.environ.get("SIM_OWN"): put(0x3F0000, bytes(int(x) for x in os.environ["SIM_OWN"].split(",")), 3)
put(0x8000, open(os.environ.get("SIM_PARTITIONS", home + "build/.pio/build/panda/partitions.bin"), "rb").read(), 0x1000)
if nvs: put(0x9000, open(nvs, "rb").read(), 0x3000)
put(0x10000, open(app0, "rb").read(), 0x1F0000)
if app1 != "-": put(0x200000, open(app1, "rb").read(), 0x1F0000)
open(out, "wb").write(flash)
