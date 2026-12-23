"""usb_image.py <version> <folder> <out folder>: the file for a board with nothing on it yet, to be put on over USB.

The release's own image goes on over the air and holds the firmware alone. A blank ESP32-C3 also needs what a bar got from
its stock firmware: the program that starts it, the table of where things are kept, and the note of which slot to start. The
folder holds the build's bootloader.bin, partitions.bin and firmware.bin, and the framework's boot_app0.bin. All four go
into one file for the whole 4 MB, the rest of it blank, so nothing the board had before is left behind (the add-on library
needs its corner empty). It is written from address 0. It goes into panda-state-<version>-usb.zip with a page of steps. A .zip, so no bar
takes it for an update: their updater looks for panda-state-*.bin, and the page takes only .bin files.

--check <zip> <panda-state .bin>: that the firmware in the zip is that release's image, byte for byte, and the rest is in
its place."""
import io, os, struct, sys, zipfile

BOOT, TABLE, APP0, APP_ROOM, ALL = 0x0, 0x8000, 0x10000, 0x1F0000, 0x400000
STEPS = """Panda State {v} for your own ESP32-C3 board

This is for a board that has never had Panda State on it, with at least 4 MB of flash.
It writes over everything that is on the board now.
A bar that already runs Panda State does not need it: update that from its own page.
A Panda bar with its stock firmware does not either: install panda-state-{v}.bin from that bar's own page.

1. Plug the board into a computer with a USB cable that carries data.
2. In Chrome or Edge, open https://espressif.github.io/esptool-js/
3. Press Connect and pick the board. If it is not listed, hold its BOOT button while plugging it in.
4. Choose panda-state-{v}-usb.bin, set the flash address to 0x0, and press Program. It takes a minute or two.
5. When it is done, unplug the board and plug it in again.
6. Join the Wi-Fi network PandaState-Setup (password: pandastate) and open http://192.168.4.1
7. Choose "My own board" and say which pin the strip is on and how many LEDs it has.
   The board restarts. If your phone has left PandaState-Setup by then, join it again and
   open the same address: the set-up goes on with your Wi-Fi and printer.
"""

def table(raw):
    """The partition table's rows: {name: (type, subtype, offset, size)}."""
    rows = {}
    for at in range(0, len(raw), 32):
        magic, kind, sub, offset, size = struct.unpack("<HBBII", raw[at:at + 12])
        if magic != 0x50AA: break
        rows[raw[at + 12:at + 28].rstrip(b"\0").decode()] = (kind, sub, offset, size)
    return rows

def image_ok(raw, what):
    assert raw[0] == 0xE9 and struct.unpack("<H", raw[12:14])[0] == 5, what + " is not an ESP32-C3 image"
    assert raw[2] == 2, what + " is not set for DIO flash, the one mode every board takes"

def make(version, folder, out):
    read = lambda name: open(os.path.join(folder, name), "rb").read()
    boot, parts, note, app = read("bootloader.bin"), read("partitions.bin"), read("boot_app0.bin"), read("firmware.bin")
    rows = table(parts)
    assert rows["app0"][2] == APP0 and rows["app0"][3] == APP_ROOM and len(app) <= APP_ROOM - 0x10000, rows
    assert ("PANDA-STATE-IMAGE:all;%s " % version).encode() in app[:1024], "firmware.bin is not version " + version
    image_ok(boot, "bootloader.bin"); image_ok(app, "firmware.bin")
    flash = bytearray(b"\xff" * ALL)
    for at, data, end in ((BOOT, boot, TABLE), (TABLE, parts, rows["nvs"][2]), (rows["otadata"][2], note, APP0), (APP0, app, APP0 + APP_ROOM)):
        assert at + len(data) <= end, (hex(at), len(data))
        flash[at:at + len(data)] = data
    name = "panda-state-%s-usb" % version
    path = os.path.join(out, name + ".zip")
    with zipfile.ZipFile(path, "w", zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        for inner, data in ((name + ".bin", bytes(flash)), ("HOW TO.txt", STEPS.format(v=version).replace("\n", "\r\n").encode())):
            info = zipfile.ZipInfo(inner, (2026, 1, 1, 0, 0, 0)); info.compress_type = zipfile.ZIP_DEFLATED; info.external_attr = 0o644 << 16
            z.writestr(info, data)
    print(path, os.path.getsize(path), "bytes,", len(flash), "unpacked")
    return path

def check(path, release):
    app = open(release, "rb").read()
    with zipfile.ZipFile(path) as z:
        inside = [n for n in z.namelist() if n.endswith(".bin")]
        assert len(inside) == 1 and inside[0] == os.path.basename(path)[:-4] + ".bin", inside
        raw = z.read(inside[0])
    rows = table(raw[TABLE:TABLE + 0xC00])
    image_ok(raw, "the start-up program")
    assert {"nvs", "otadata", "app0", "app1"} <= set(rows) and rows["app0"][2] == APP0, rows
    assert raw[rows["nvs"][2]:rows["otadata"][2]] == b"\xff" * (rows["otadata"][2] - rows["nvs"][2]), "the settings store is not blank"
    assert raw[rows["otadata"][2]:rows["otadata"][2] + 4] == b"\x01\0\0\0", "nothing says which slot to start"
    assert raw[APP0:APP0 + len(app)] == app, "the firmware in it is not " + os.path.basename(release)
    assert len(raw) == ALL and raw[APP0 + len(app):] == b"\xff" * (ALL - APP0 - len(app)), "the rest of it is not blank"
    print(os.path.basename(path), "holds", os.path.basename(release), "and all a blank board needs")

if sys.argv[1] == "--check": check(sys.argv[2], sys.argv[3])
else: make(*sys.argv[1:4])
