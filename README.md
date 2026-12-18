<p align="center">
  <img src="assets/banner.svg" alt="Panda State: open firmware for BIQU's Panda light boards" width="100%">
</p>

<p align="center">
  <a href="https://github.com/ImSammyTTV/Panda-State/releases/latest"><img src="https://img.shields.io/github/v/release/ImSammyTTV/Panda-State?style=for-the-badge&color=ff7a3d&label=Download" alt="Latest release"></a>
  <a href="https://github.com/ImSammyTTV/Panda-State/releases"><img src="https://img.shields.io/github/downloads/ImSammyTTV/Panda-State/total?style=for-the-badge&color=f5b400&label=Downloads" alt="Downloads"></a>
  <img src="https://img.shields.io/badge/ESP32--C3-4%20boards-2f2f35?style=for-the-badge" alt="ESP32-C3, four boards: Panda Status P2, Panda Status, Panda Lux RGB, Panda RGB Controller">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-00c46a?style=for-the-badge" alt="MIT license"></a>
  <a href="https://ko-fi.com/imsammyttv"><img src="https://img.shields.io/badge/Buy_me_a-drink-ff5e5b?style=for-the-badge&logo=kofi&logoColor=white" alt="Buy me a drink on Ko-fi"></a>
</p>

# Panda State

Open replacement firmware for BIQU's Panda light boards: the **Panda Status
P2**, the original **Panda Status**, the **Panda Lux RGB** and the **Panda RGB
Controller** (the last not yet tried on hardware). It does what stock does,
then adds a real cool-down, dozens of effects, add-ons, Home Assistant,
Klipper, updates from GitHub and an open API.

## Highlights

- 🔗 **Pairs with the printer by itself**, and keeps stock's Wi-Fi and pairing: nothing to retype.
- 🖨️ **Bambu Lab or Klipper**: follows a Bambu printer over its LAN link (tested on an X2D; a P3C owner reports it works, with its 16-character serial), or any Klipper printer through Moonraker.
- 🏠 **Home Assistant** over MQTT: the bar appears by itself as a light with sensors, ready for automations.
- 🌡️ **A real cool-down** after a print: the bar drains as the bed cools, then says *Ready*.
- 🎨 **Every state restyled**: nine states, including *preparing* (heating, levelling and calibrating before the first layer), each with two colours, an effect from a growing list, a speed, its own brightness and a time limit, and any of them can be switched off.
- 🧩 **Add-ons and a store**: the loaded filament's colour and how much is left on the spool, AMS dryness, time left, heating up, a maintenance reminder, weather for your town, storm risk, air quality and prices. Looks and animations are effects on the state cards rather than add-ons, and you can still upload one of your own.
- ⬆️ **Updates from GitHub**, checked against the release's checksums, installed with one click.
- 📶 **Its own hotspot** when Wi-Fi fails, so you can always reach it.
- 🎵 **Music mode**, a **schedule**, and an **open HTTP API** for your own apps.

## Quick start

1. Find the bar's address (the stock app or your router shows it).
2. Download `panda-state-<version>.bin` from the [latest release](https://github.com/ImSammyTTV/Panda-State/releases/latest). It is the one file for every board in [Which boards](#which-boards): the bar works out which it is.
3. Open `http://<bar address>/`, find the firmware update section, and upload the file.

The bar restarts into it in a few seconds, on the same Wi-Fi and still paired.
From then on it updates itself: **Firmware → Check for updates → Install**.

It keeps the name its stock firmware had on your network (0.7.6 and later), so
the page is also at `http://PandaStatusP2.local` (P2), `http://PandaStatusV1.local`
(original Status), `http://PandaLuxRGB.local` (Lux RGB) or
`http://PandaRGBController.local` (RGB Controller). `http://pandastatus.local`
works on every board. To give it a name of your own, set **Name on the
network** in the Wi-Fi section (0.7.7 and later); the names above keep working.

---

<a id="which-boards"></a>

<details>
<summary><b>🔌 Which boards</b></summary>
<br>

All four are ESP32-C3 boards from BIQU, and from 0.8.0 one file,
`panda-state-<version>.bin`, runs on all of them. The pins differ, and the wrong
pins on the wrong board is not something to guess at, so the bar goes by what
is already on it: the stock firmware it is installed over names its board, and
so does an earlier Panda State. It settles this once, on its first start, and
remembers it.

| Board | LEDs | Status |
|---|---|---|
| **Panda Status P2** | 25 on GPIO 5, microphone, button | ✅ Made and tested on it |
| **Panda Status** (original) | WS2812 strip on GPIO 5, length set on the page | ✅ Reported working by an owner (0.7.28), on A1 Mini, P1S, P2S and P3C |
| **Panda Lux RGB** (PX and PX2) | 16 RGBW (WS2814) LEDs on GPIO 5, length set on the page | ✅ Reported working by an owner (0.7.30), on an X2D |
| **Panda RGB Controller** | Two 12 V RGB channels on PWM (GPIO 10/1/4 and 6/0/5), colour order RGB | 🧪 Not yet run on one |

**If the lights stay off.** *Firmware → This board is a* shows which board the bar took itself for, and sets it. A bar with nothing on it that says (or one that had another board's file put on it by mistake, before 0.8.0) leaves its lights off or gets them wrong until it is set there; nothing needs installing again. A bar that does not know its board keeps its settings and still answers at the `.local` name it had. If the page says the firmware it replaced is for a board that is not in the table above, do not pick one: use *Switch to the stock firmware* instead.

**The four other files in a release** (`panda-p2-custom-<v>.bin` and so on) are copies of the same one, under the names bars on 0.7.32 and earlier look for when they update themselves. There is no need to download them.

**Mounting on a Bambu Lab P3C:** [P3C Panda Status P2 bracket](https://makerworld.com/en/models/3805311-p3c-panda-status-p2-bracket) on MakerWorld, by andk1987, who reports the firmware works on a P3C.

The pins for the three other boards were read out of BIQU's own firmware
for each (the LED channel set-up in the original Panda Status V1.0.3, the Lux
RGB V1.0.0 and the RGB Controller V1.0.2), not guessed. Owners have run the
original Panda Status and Panda Lux RGB builds; the RGB Controller build has not
been run on that hardware yet. If you do, an issue saying
how it went is very welcome. On those boards:

- **Music mode** is P2-only: it needs the P2's ES8311 microphone.
- **The button** only does the 5-second hold for the hotspot.
- **The original Panda Status and the Lux** show the 25-LED picture stretched
  over however many LEDs the strip has (*What each state looks like → LEDs on
  the strip*).
- **The RGB Controller** shows the bar's average colour on both channels, or
  with *Split the bar* the first half on channel 1 and the second on channel 2.
- **The Lux's white channel** is not used yet: its LEDs are RGBW and get
  four bytes each, but the white one is left off, so colours come from red,
  green and blue only.
- They install the same way, through stock's updater. Stock stays in the
  other slot only if those boards use the same two-slot layout as the P2, which
  is likely (same BIQU firmware family) but not checked.

**Not supported: the Panda Vent.** Its board is a different chip (the original
ESP32, not a C3) and its main job is a motor, whose driver and end-stop
sensing would have to be worked out from its firmware before anything could
safely move it.

</details>

<details>
<summary><b>📸 A tour of the bar's page</b></summary>
<br>

<p align="center"><img src="docs/page-tour.gif" alt="A tour of the page: the live bar and the four tiles, the state cards, the add-ons and store, then Wi-Fi and firmware" width="560"></p>

The live bar comes first, then four tiles for the printer, Wi-Fi, firmware and Home Assistant (each opens its section). Every section folds away, and a closed one still says how things are:

<p align="center"><img src="docs/web-page-overview.png" alt="The live bar, the four tiles, and every section folded with a one-line summary" width="560"></p>

Each state is a card with a picture of its effect in its own colours; **More** gives it its own brightness and a time limit:

<p align="center"><img src="docs/web-page-states.png" alt="The state cards, each with a strip of its effect, its colours, effect, speed and badges" width="560"></p>

The add-ons, with the store read from this repository:

<p align="center"><img src="docs/web-page-addons-store.png" alt="The add-on on the bar now, and the store's cards with colour previews" width="560"></p>

Wi-Fi with its hotspot fallback, and updates straight from GitHub:

<p align="center"><img src="docs/web-page-wifi-firmware.png" alt="The Wi-Fi section with the hotspot settings, and the Firmware section showing it is up to date" width="560"></p>

On a phone the page is one column, with a tab bar along the bottom:

<p align="center"><img src="docs/web-page-phone.png" alt="The page on a phone: the live bar, the tiles, and the tab bar" width="300"></p>

*Network names, addresses and passwords replaced with examples.*

</details>

<details>
<summary><b>✨ Everything it does</b></summary>
<br>

- **Pairs with the printer by itself.** Printer address, serial number and
  access code on the bar's page. A bar already paired on stock keeps its
  pairing **and** its Wi-Fi.
- **A real cool-down after a print.** Stock shows a finished print in its own
  green whatever you choose. Here the bar drains as the bed cools and only then
  says *Ready*, with the time and bed temperature you set.
  Or have it go back to idle as soon as the printer's door is opened after a
  print, on printers with a door sensor. A pause can also be told apart: tick
  *Show Error when the printer pauses for a problem* (Bambu Lab, off by
  default) and a print stopped by a fault shows as *error*, not *paused*.
- **Every state restyled.** Idle, preparing, printing, paused, finished,
  cooling, ready, error and offline each get two colours, an effect, a speed,
  their own brightness, and a time limit after which the bar moves on (stock
  offers three colours). With *fill*, a second colour you pick is the
  background of the unfilled part. *Preparing* covers what a print does before its first
  layer: on Bambu printers heating the bed and nozzle, levelling, vibration
  compensation and nozzle cleaning; on Klipper everything before the first
  extrusion. Untick a state's **On** and the bar skips it: cooling off goes
  straight to green when a print ends, preparing off shows the printing look.
- **Dozens of effects, with more in each release:** solid, breathe, fill, flash, chase, rainbow,
  gradient, waves, scroll, theatre, scanner, meteor, fire, twinkle, sparkle,
  rain, aurora, heartbeat, strobe, candle, ripple, stack, fade, plasma, lava,
  juggle, bounce, dissolve, fireworks, lightning, highlight and drip. Each
  state card plays its look as the bar would. *Try* shows any
  look on the bar for a few seconds.
- **Music mode.** A sound-level meter from the built-in microphone, with low,
  medium, high or auto sensitivity.
- **Schedule.** Dark or dimmed by the clock; the time comes from the internet.
- **Add-ons, with a store.** Show something else when the printer has nothing
  to say: a look, meters, an animation, a live meter from a web address, or
  the colour of the filament the printer is using (read from its AMS, on a
  dual-nozzle X2D or H2D from whichever nozzle is in use). From what a Bambu
  printer reports: how much is left on the loaded spool, how damp the AMS is,
  the time left on a print, the nozzle and bed heating up, and the chamber
  warming. A maintenance reminder counts print hours and asks for a clean
  after 200.
  Pick from the [store](addons/store), upload a file of your own, or have any
  program on your network post to the bar. The bar keeps up to six add-ons,
  so switching between them is instant, with nothing to download. Tick
  **Take turns** on two or more and the bar moves between them, each for as
  long as you choose (10 seconds to 15 minutes).
- **Updates from GitHub.** The bar finds the newest release here, checks it
  against the release's SHA256 checksums, and installs it on trial. The bar
  itself fills in blue as it goes. An optional daily check only tells you; it
  never installs by itself.
- **Its own hotspot.** After a minute without Wi-Fi the bar starts its own
  network so you can fix its settings; it goes again once Wi-Fi is back. It can
  also stay on, with your own name and password, and the page can scan for
  networks.
- **Klipper as well as Bambu Lab.** Choose *Klipper (Moonraker)* in the
  Printer section and give its address: the bar asks Moonraker every two
  seconds for the job state, progress and bed temperature, and the same
  cool-down applies. A Moonraker API key is optional, for installs that ask
  for one.
- **Home Assistant.** Give it your MQTT broker (the Mosquitto add-on, usually)
  and the bar appears under MQTT devices with no YAML: a light (on, off,
  brightness, colour and effect; *Follow the printer* hands it back), sensors
  for what it is showing, the print's progress and its Wi-Fi signal, and on the
  P2 a Mode select. Automations can also publish `{"state":"printing",
  "progress":42}` to `panda/<id>/state/set`.
- **A controller can drive it.** A home-automation system or script can post
  the printer's state; the bar follows it while it keeps posting.
- **Its own web page**: the live bar first, tiles for the printer, Wi-Fi,
  firmware and Home Assistant, and a card per state. Works on a phone, with a
  tab bar along the bottom, and needs no internet. The store's cards play each
  add-on as the bar would, from a copy of the bar's own effects.

**The button on the bar:** press once for the next Music sensitivity, twice to
switch between Music and following the printer, hold five seconds to start the
hotspot.

</details>

<details>
<summary><b>🔧 The hardware, and why this is possible</b></summary>
<br>

BIQU publish no source code or schematics for the P2. Their
[product page](https://neo.bttwiki.com/en/docs/panda-series/module/panda-status-p2/)
gives the module, board size and power; the rest was read out of the stock
firmware and confirmed on a working bar. [HARDWARE.md](HARDWARE.md) has every
detail and how it was found.

| | |
|---|---|
| Processor | Espressif **ESP32-C3** (ESP32-C3-MINI): RISC-V, 160 MHz, 400 KB SRAM, 2.4 GHz Wi-Fi |
| Board | 96 × 17 mm, built into the light strip, which sticks to the heated bed |
| Power | USB-C, 5 V (rated 5 V 3 A); 3.3 V logic |
| Flash | 4 MB: two 1.94 MB firmware slots plus settings |
| LEDs | 25 addressable WS2812-style LEDs, GRB, data on GPIO 5 |
| Microphone | ES8311 codec: I2C on GPIO 2/3 (0x18), I2S on GPIO 0/1/4/7/10 |
| Button | GPIO 9 |
| USB-C | CH340 USB-serial bridge (flashing and logs, 115200 baud) |
| Speaker | None found |
| Stock firmware | V1.0.0, ESP-IDF v5.3.1 + ESP-ADF |

It works because:

1. **Nothing is locked.** No secure boot, no flash encryption, no firmware
   signing: the bar runs any valid ESP32-C3 image.
2. **Stock's own updater accepts it.** It writes a new image into the slot that
   is not running, so the custom firmware goes on over Wi-Fi and stock stays
   whole in the other slot.
3. **Every pin could be found** in stock's own set-up code.
4. **The printer talks openly on the LAN**, over MQTT with TLS (port 8883,
   user `bblp`, password = the access code). Its ~31 KB message each second is
   too big for this chip to hold beside a TLS session, so the firmware reads it
   as a stream and keeps only the job state, progress and bed temperature.

</details>

<details>
<summary><b>📥 Installing and updating, in detail</b></summary>
<br>

**First install, from the stock firmware.** Open `http://<bar address>/`, find
the firmware update section, and upload `panda-state-<version>.bin`. Or
from a terminal:

```sh
curl -X POST http://<bar address>/ota \
     -H "OTA-Type: ota_fw" \
     -H "Content-Type: application/octet-stream" \
     --data-binary @panda-state-<version>.bin
```

Check the file against the release's `SHA256SUMS.txt` first. The bar restarts
into it within a few seconds, joins the same Wi-Fi and keeps its pairing.

**Updating.** From 0.6.2 the bar updates itself: **Firmware → Check for
updates → Install**. It refuses anything that does not match the release's
checksums, and restarts into it on trial. *Install file* still takes a `.bin`
you downloaded yourself; it turns away one of the per-board files of 0.7.32
and earlier where that was made for another board, before writing anything. (0.6.0 and 0.6.1 could not download: install 0.6.2 or
later by hand once.)

**Keeping stock.** Any update goes into the *other* slot, which replaces what is
there, stock included. To keep stock in it, update through stock instead: press
*Switch to the stock firmware*, then upload the new image through stock as
above. Or save a copy of stock first (*Dump stock firmware*) and update the easy
way: the copy can be put back any time.

</details>

<details>
<summary><b>🛟 Staying safe</b></summary>
<br>

- **Two slots.** An update always goes into the slot that is not running.
- **Trial period.** A new build that is not on Wi-Fi within 2 minutes hands the
  bar back to the other slot by itself, and so does one that crashes before
  then. With no Wi-Fi details to go on it starts its hotspot at once and waits
  10 minutes for them. Until a build has passed, nothing can be installed over
  the other slot.
- **Microphone guard.** If starting the microphone ever brings the chip down,
  the next start leaves it off, so the bar stays reachable.
- **Hotspot.** After a minute without Wi-Fi (or a 5 s button hold) the bar
  starts `PandaP2-Setup` (`PandaState-Setup` on the other boards), password `panda` + the last six hex digits of its MAC
  (the page shows it). Join it and open `http://192.168.4.1/`. It cannot be
  switched off for good.
- **States that do not go on for ever.** Under each state's **More**, *Show it
  for* sets how many minutes it is shown before the bar goes back to its idle
  look; idle and offline go dark instead (0.7.15 and later; 0, the default,
  shows it as long as it lasts). Handy for errors: a failed print stays
  "failed" on the printer until the next one starts. **More** also gives each
  state its own brightness.
- **A report for bug reports.** *Save a report* in the Firmware section
  downloads what the bar is doing, its settings and a log of recent events
  (0.7.14 and later). The log survives a restart or a crash, not a power cut.
  After a crash it also says where in the firmware the bar fell over, so the
  fault can be traced. It also says what the LEDs are showing and what decided
  it, what is in the other slot, the chip, the printer's model and what it last
  said, why Wi-Fi last dropped, and how much memory and stack each part has had
  to spare.
  It holds no Wi-Fi name or password, access code, serial number or Home
  Assistant login: the printer is named by its model, worked out from the
  first three characters of its serial, which say nothing else. Attach it to a [new issue](https://github.com/ImSammyTTV/Panda-State/issues/new).
- **Updates are checked.** Downloads must match the release's SHA256 checksum,
  and HTTPS is checked against built-in root certificates, never skipped.
- **Stock's settings are never written**, so going back to stock finds
  everything as it was.

</details>

<details>
<summary><b>↩️ Going back to the stock firmware</b></summary>
<br>

This project does not distribute BIQU's firmware. The way back is the copy of
stock your own bar already has:

- **Stock is in the other slot** after the first install, and stays there as
  long as you update through stock (see *Keeping stock* above). Press **Switch
  to the stock firmware** on this firmware's page.
- **Save a copy of it** with **Dump stock firmware** in the Firmware section
  (0.7.5 and later), ideally right after the first install. The button is
  always there (0.7.13 and later) and is named for what it would save: once an
  update has written over stock it reads **Dump previous version**.
  It is the stock firmware image only, with no Wi-Fi password or printer code
  in it. If an update has since written over stock's slot, put the copy back
  with **Install file**, which writes it into the other slot.
- **A full backup before the first install** is the surest way back of all,
  over USB-C with Espressif's `esptool` (115200 baud):
  `esptool.py --baud 115200 read_flash 0 0x400000 backup.bin`. Keep it to
  yourself: it holds your Wi-Fi password and printer access code. To restore,
  `esptool.py --baud 115200 write_flash 0 backup.bin`.

Back on stock, its own defaults apply: `http://PandaStatusP2.local`, hotspot
`Panda_Status_P2_…` with password `987654321` at `192.168.254.1`.

</details>

<details>
<summary><b>🧑‍💻 The API, for your own apps</b></summary>
<br>

JSON in, JSON out, no sign-in (the same as stock: anything on your network can
use it). `GET /api` returns this list.

| Call | Body | What it does |
|---|---|---|
| `GET /api/status` | | Everything: what is showing and why, printer link (with the loaded filament and every AMS tray), microphone, clock, add-ons, settings, the 25 LEDs |
| `GET /api/frame` | | Just the 25 LED colours, as 150 hex digits |
| `POST /api/state` | `{"state":"printing","progress":42}` | A controller saying what the printer is doing; repeat at least every 45 s |
| `POST /api/addon` | see below | A program saying what it wants shown |
| `POST /api/addonfile` | `{"url":"https://…"}`, `{"file":{…}}`, `{"use":"<id>"}`, `{"remove":true,"id":"<id>"}`, `{"maintenanceDone":true}` | An add-on the bar runs itself ([format](addons/store/README.md)). Each one added is kept (up to six; `library` in the status lists them) and `use` switches to a kept one without downloading; `remove` without an id removes the one running; the last starts a maintenance reminder's count again |
| `GET /api/log` | | A report for a bug report: version, state, settings and recent events, with nothing secret |
| `POST /api/config` | any subset of the settings | `pauseError`, `brightness`, `mode`, `music.sensitivity`, `states.<state>.{colour,colour2,effect,speed,level,limit,on}`, `cool.{minutes,target}`, `schedule.{…}`, `time.{tz,zone}`, `addon.{show,when,rotate,every}`, `order`, `reversed`, `glow` (false: unlit LEDs fully off), `doorEndsFinish` (back to idle when the door is opened after a print); `stripLength` (original Panda Status and Lux), `split` (RGB Controller) |
| `POST /api/preview` | `{"state":"cooling","progress":60,"seconds":8}` | Show a look for a few seconds |
| `POST /api/printer` | `{"ip":"…","serial":"…","code":"…"}` | Pair with a Bambu printer; `{"forget":true}` unpairs. The code is never sent back out |
| `POST /api/printer` | `{"type":"klipper","host":"…","port":7125,"key":"…"}` | Follow a Klipper printer through Moonraker instead; the key is optional and never sent back |
| `POST /api/ha` | `{"on":true,"host":"…","port":1883,"user":"…","password":"…","prefix":"homeassistant"}` | Home Assistant over MQTT; anything left out is kept, the password is never sent back |
| `POST /api/update` | `{"check":true}`, `{"install":true}`, `{"auto":true}` | Updates from GitHub |
| `POST /api/wifi` | `{"ssid":"…","password":"…"}` | Save Wi-Fi and restart to join it (no restart while a new version is on trial) |
| `GET /api/wifi/scan` | | Networks in range |
| `POST /api/ap` | `{"always":false,"ssid":"…","password":"…"}` | The hotspot |
| `POST /api/slot`, `/api/reboot`, `/api/factory` | | Other slot; restart; clear settings |
| `POST /api/board` | `{"board":"p2\|status\|lux\|rgb"}` | Say which board this is, where the bar could not tell or has it wrong; it restarts |
| `POST /update` | multipart file | Install a `.bin` into the other slot |

States: `idle`, `preparing`, `printing`, `paused`, `finished`, `cooling`, `ready`, `error`, `off`.

</details>

<details>
<summary><b>🧩 Writing an add-on</b></summary>
<br>

**As a file** the bar runs itself (a look, meters, an animation, or a live meter
from a web address): see the [store's README](addons/store/README.md) for the
format, and upload it from the page or add it to the store.

**As a program** anywhere on your network: post what to show, and keep posting.
Each post lapses after its `ttl` (seconds), so a program that stops is dropped by
itself. Send **one** of these with an `id`, and optionally `name` and `ttl`:

```json
{"id":"demo","name":"Demo","look":{"colour":"#8000FF","effect":"breathe","speed":40}}
{"id":"demo","name":"Demo","meters":[{"value":63,"colour":"#D97757"},{"value":20,"colour":"#3B82F6"}]}
{"id":"demo","name":"Demo","frame":["#FF0000","#FF0000","… 25 colours in all …"]}
```

`{"id":"demo","remove":true}` withdraws it. The answer's `"picked"` says whether
yours is the one the owner chose.

```sh
curl -X POST http://<bar address>/api/addon -H "content-type: application/json" \
     -d '{"id":"demo","name":"Demo","meters":[{"value":63,"colour":"#D97757"}]}'
```

`addons/meter.py` turns any command that prints a number from 0 to 100 into a
meter:

```sh
python3 addons/meter.py --bar 192.168.1.50 --id disk --name "Disk used" \
    --command "df --output=pcent / | tail -1 | tr -dc 0-9"
```

</details>

<details>
<summary><b>🛠️ Building from source</b></summary>
<br>

PlatformIO, Arduino framework for ESP32-C3 (`espressif32@6.9.0`):

```sh
cd firmware
pio run              # one image for every board: .pio/build/panda/firmware.bin
```

`firmware/partitions.csv` is the stock table, unchanged, so stock and custom can
sit side by side. The image must stay under 1.94 MB.

</details>

---

## Disclaimer

**Unofficial**, and not made or supported by BIQU, BigTreeTech or Bambu Lab.
Made and tested on the **Panda Status P2**. Owners report the original Panda
Status and Panda Lux RGB builds work. The Panda RGB Controller build uses pins
read out of BIQU's own firmware for that board, but **has not been run on that
hardware yet** (see [Which boards](#which-boards)).

Provided **as is**, without warranty of any kind. Installing third-party
firmware may void your warranty and can leave a device unusable. **The authors
accept no responsibility or liability** for any damage, loss, injury, failed
prints or other consequence of using, installing or being unable to use this
firmware. You alone decide whether to use
it.

BIQU, BigTreeTech, Panda Status, Panda Lux, Panda Vent, Bambu Lab, P2S, X2D,
Klipper and Home Assistant are trademarks of their owners, used here only to
say which hardware and software this works with.

## Licence

The firmware, its page and the add-on script are [MIT licensed](LICENSE).
