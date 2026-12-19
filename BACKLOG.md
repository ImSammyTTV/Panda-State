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

## Panda Aura (BIQU, for the A1 and A1 mini) as a board

**Done (2026-12-20, 7e1168a),** as PopStatus was: without a board here, marked
"Not tried yet". The slot size came from its stock page (0x1A0000), so room is
settled. Left: the speaker (no sound), and what the 9 LEDs on GPIO 1 are.

**What:** run Panda State on BIQU's Panda Aura. Not started: this is what its
stock images say, for deciding whether to.

**Read out of** `panda_aura_a1_v1.0.0.bin` and `panda_aura_a1mini_v1.0.0.bin`
(github.com/bigtreetech/PandaAura, 2026-12-19, not run). Projects
`panda_aura_a1` / `panda_aura_a1mini`, ESP-IDF v5.4.1, its own code, not the
P2's. Its log messages are compiled out, so this comes from the code itself.

| What | Value | Where in the image |
|---|---|---|
| Panel | GPIO 0, RMT 10 MHz; 60 LEDs on the A1 build, 42 on the A1 mini; sent green, red, blue | the channel set-up; the loops that fill the buffer (to 59 / 41) and send 180 / 126 bytes |
| Second output | GPIO 1, RMT 10 MHz; 27 bytes a frame (9 three-byte pixels), also G, R, B | the two-channel send; nothing else is ever sent on it |
| Buttons | GPIO 9 and GPIO 2 | the button library's two buttons |
| Speaker | I2S: MCLK 4, BCK 6, WS 5, DOUT 7, no input. Amplifier enable on GPIO 3 | the board file's I2S pins; GPIO 3 set as an output and switched beside it |
| Sounds | MP3s (beep, prompt, pulse, custom_alarm, custom_done) in a FAT partition labelled `storage`; the 640 KB "sound firmware" (`panda_aura_v1.0.0.img`) is its image | the mount, the file names, the `ota_img` path |
| Updater | `POST /ota`, `OTA-Type`: `ota_fw`, `ota_img`, `ota_mp3_alarm`, `ota_mp3_done` | the handler |
| Wi-Fi record | `app_nvs` / `wifi_info`, 244 bytes: name at 0 (33), password at 33 (64), as the P2's, then more | where the fields are used |
| Pairing record | `app_nvs` / `bambu_mqtt_info`, 169 bytes: address at 0 (16), access code at 16 (9), serial at 25 (16), as the P2's, then 128 more at 41 | the same |

**Safe to install, as far as the image shows.** Its `ota_fw` path is ESP-IDF's
own (begin, write, end, set boot) with no check that the file is BIQU's, so it
would take Panda State, and it cannot leave the bar half-installed: a write past
the slot is refused, and the image is checked before the bar starts it. Panda
State never touches the `storage` partition, so going back to stock keeps the
sounds.

**What stands in the way:**
- **Room.** The partition table is not in the image. The sounds take 640 KB
  of the 4 MB, so each app slot is at most about 1.6 MB (0x1A0000), maybe 1.5 MB.
  Panda State is 1.54 MB: it may fit with almost nothing to spare, and its
  add-on library (which wants 1.9 MB slots) would not be kept. Every later
  release would have to stay under the Aura's slot. Needs the table read off a
  real Aura (`esptool read_flash 0x8000 0x1000`) before anything is built.
- **Stock settings.** Panda State reads the P2's 228- and 57-byte records with
  buffers of exactly that size, so on an Aura nothing carries over (it fails
  cleanly, no garbage). Reading the first fields of the bigger records would fix it.
- **The speaker.** Panda State plays no sound. It would keep GPIO 3 low so the
  amplifier stays off; playing the stock MP3s would be new work (an MP3 decoder
  is a lot of flash, which is already the short thing).
- **The panel's shape** (60 / 42 LEDs) and what the 9 pixels on GPIO 1 are on
  the real thing (the wiki talks of a 20-LED RGBW strip) are not known.

On Panda State today an Aura is "not yet known", so no pin is touched, and the
page says the firmware it replaced is not a board it is made for.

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
