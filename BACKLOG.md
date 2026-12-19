# Backlog

Ideas that have been talked through and put aside for now. Each one says what
was decided, so it does not have to be worked out again.

## Sound from a phone or computer for Music mode

**What:** Music mode on boards without a microphone (the original Panda Status,
the Lux RGB and the RGB Controller), and on a P2 as well, using the microphone
of a phone or computer instead.

**Why it is parked:** a browser only lets a page use the microphone if the page
is secure (https). The bar's own page is plain http, so it cannot be done on
the bar's page. The ways round that were weighed:

- **https on the bar:** ruled out. Each https connection needs about 35-40 KB,
  and the bar's lowest free memory is already about 47 KB while it fetches an
  add-on or checks for updates. A certificate the bar makes itself also brings
  up a full-page "Your connection is not private" warning in every browser.
- **A "Listen" page on the project's site (GitHub Pages):** the plan if this is
  picked up. It needs internet only on the first visit; after that it saves
  itself on the device (a service worker) and works with no internet. The sound
  stays on the device: only the loudness goes to the bar, about 12-15 times a
  second, inside the home network.
- **A page saved as a file on the computer:** possibly works in Chrome on a
  computer, untested; awkward on phones.

**Where it works:** Chrome on computers and Android, which lets a secure page
talk to a device on the home network after asking once ("local network access").
Not Safari, not Firefox, and not on iPhone (every browser there uses Safari's
engine). The device has to stay on the page with the screen on.

**What the bar needs (sketched, not kept):**

- `POST /api/sound {"db": -35.2, "name": "..."}`: the room's loudness in dB
  relative to full scale. It feeds the same level code the P2's microphone
  uses (the auto floor and peak, the sensitivity, the meter), and is followed
  while it keeps coming (2.5 s).
- Open to other sites: `Access-Control-Allow-Origin: *`, an `OPTIONS` answer,
  and `Access-Control-Allow-Private-Network: true`.
- Music mode taken on every board, and drawn only while there is something to
  follow: the P2's microphone, or a device sending sound. Otherwise the bar
  follows the printer. (Turning Music mode away on other boards would also
  refuse a whole change sent from a linked P2.)
- `/api/status` `mic.device` names what is listening; the log says when a
  device starts.
- The bar's page: the Mode row shown on every board, with a "Use a phone or
  computer's microphone" link to the Listen page, carrying the bar's address.

## Wired microphone for the other boards

A small I2S microphone module (INMP441 type) on three free pins would give
Music mode on any board without a phone or computer. Needs someone to measure
which pins are free on the original Panda Status, the Lux RGB and the RGB
Controller first (HARDWARE.md covers only the P2), and it means soldering.

## Claude and Codex usage add-on

**What:** an add-on anyone can use that shows how much of their Claude or
Codex allowance they have used, for example two meters side by side: the
5-hour limit and the weekly one, each filling as they get close.

**Why it cannot be a plain store add-on:** a store add-on's live meter
(`source`) only reads public addresses with no sign-in, and the bar has no way
to send a key or token. Someone's usage belongs to their account, so the bar
cannot fetch it itself. An admin key for paid API usage is out for the same
reason.

**The plan if this is picked up:** a small program the owner runs on the
computer where they use Claude Code or Codex, built like `addons/meter.py`. It
reads the usage those tools already keep on that computer and posts it to the
bar as meters (with a `ttl`, so the meter goes away if the program stops). It
would be listed in the store with a "run this on your computer" note.

**To find out first:** whether the two tools keep real limit percentages on
the computer, or only token counts. That decides whether the meters can show
"how close to your limit" or only "how much was used".

- Codex: its session logs are thought to record how much of each limit is
  used. Not checked: no Codex sessions on the computer this was written on.
- Claude Code: not known whether the plan's limits are kept anywhere a
  program can read.

**A smaller extra with no sign-in:** an add-on showing whether Claude or
ChatGPT is having an outage, read from their public status pages. Those pages
report words ("major outage"), and the bar's live meters read only numbers, so
it needs a firmware change: a `source` that maps text values to colours or
effects.

## PopStatus (BIQU, for the Snapmaker U1) as a board

**What:** run Panda State on BIQU's PopStatus light bar. Bars can already follow
a Snapmaker U1 (Klipper link, 42c7c9f), so a PopStatus on Panda State would get
everything else the bar does.

**What its stock image says** (`pop_status_v1.0.0.bin` from
github.com/bigtreetech/PopStatus, sha256 eeb95f7d…78b3f, read 2026-12-19, not
run): project `u1_status_2026_06_25`, ESP-IDF v5.3.1 with ESP-ADF, built from
the same code as the P2's stock firmware (same `my_board_v1_0` board file,
same updater). The hardware is the P2's with 27 LEDs instead of 25:

| What | Value | Where in the image |
|---|---|---|
| LEDs | 27, RMT at 10 MHz, 64 symbols, queue 4 | the LED set-up; 27 throughout the LED code |
| LED pin | GPIO 5 | the LED table in RAM (gp - 1224, entry 0, +16) |
| Codec I2C | SDA 2, SCL 3 (ES8311) | `get_i2c_pins` |
| Codec I2S | MCLK 0, BCK 1, WS 4, DOUT 7, DIN 10 | `get_i2s_pins` |
| Button | GPIO 9 | the button set-up, then the `button_tick` timer |
| Updater | `POST /ota`, `OTA-Type: ota_fw`, as the P2's | strings |
| Pairing record | NVS `moonraker_info` (the P2 has `bambu_mqtt_info`); layout not read | strings |
| Hostname, hotspot | `PopStatus`, `Pop_Status_…` | strings |

**Still open:** the partition table (in the device's flash, not in the image).
The P2's stock app is 1.45 MB, which needs its 0x1F0000 slots; the PopStatus
shares its code, so the same table is likely but not confirmed. Panda State is
1.54 MB and assumes those slots. Also open: colour order and LED direction, and
the layout of `moonraker_info` (to keep an updated PopStatus paired to its U1).
Nobody here has one: a PopStatus owner would have to try the first install.

## Panda Aura (BIQU, for the A1 and A1 mini) as a board

**What its stock images say** (`panda_aura_a1_v1.0.0.bin` and
`panda_aura_a1mini_v1.0.0.bin` from github.com/bigtreetech/PandaAura, read
2026-12-19, not run): projects `panda_aura_a1` / `panda_aura_a1mini`, ESP-IDF
v5.4.1, its own code (not the P2's). Two LED outputs, both RMT at 10 MHz, 48
symbols: `led_chan` on GPIO 0 and `led_chan1` on GPIO 1, most likely the panel
and the RGBW strip (the A1 Plus drives both). Pixel buffers of 180 bytes (60 LEDs,
three bytes each: the A1 panel); the A1 mini panel has 42, the strip 20 RGBW.
It plays MP3s itself (esp-mp3 over I2S, pins not read yet) from a FAT image in
flash: the 640 KB "sound firmware" (`panda_aura_v1.0.0.img`) is that partition.

**Why it is harder:** that sound partition takes flash from the app slots, so
Panda State (1.54 MB, built for 0x1F0000 slots) may not fit over the air, and its
updater and add-on library assume its own table. Needs the partition table read
off a real Aura before anything else, then the I2S pins, which output is which,
and the strip's colour order.

## Usage count

**What:** let owners choose to have their bar counted, so the project knows
how many bars are in use and on which boards. Since 1.0 there is one firmware
for every board, so the downloads no longer say which boards people have.

**Why it is parked:** there is no place to send the counts that sits right
with an open-source project. Every option weighed meant either a large company
in the middle, the owner's personal site, a separate domain and server to keep,
or a plain IP address that breaks if the server moves. 1.0 ships without it,
and the set-up guide has four steps.

**What was decided, for when it comes back:**

- Off until the owner chooses. Two equal buttons, "No thanks" and "Count my
  bar", nothing pre-chosen. Asked as the last set-up step, and once after
  updating, with a switch in Settings to change it later.
- Worded "Help make Panda State better", with "See exactly what is sent"
  showing the real values from the bar.
- Once a day, six fields only: a random ID made on the bar (not from the MAC,
  new after a factory reset), the board, the version, how the board was worked
  out, whether the last restart was a crash (and where), and the printer model
  (from the first three characters of the serial; the serial is never sent).
- Nothing about the owner or their network. The receiver keeps no addresses,
  and the totals are private.
- Turning it off sends one last "forget this bar", so the record is deleted.
- If the receiver is down, the bar skips that day. Nothing else depends on it.

**Where the work is:** branch `backlog/usage-count`. The bar remembers the
choice (`count`, `cid`) and `GET /api/count` shows exactly what would be sent;
`tools/count-receiver/receiver.js` keeps one record per random ID. No page
for it and no sending yet.

**Partly instead:** name each release's firmware copy by board and have the
updater download its own board's copy. GitHub's download counts then show,
per release, how many bars of each board updated, with nothing new sent.
