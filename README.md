<p align="center">
  <img src="assets/banner.svg" alt="Panda State: open firmware for BIQU's Panda light boards" width="100%">
</p>

<p align="center">
  <a href="https://github.com/ImSammyTTV/Panda-State/releases/latest"><img src="https://img.shields.io/github/v/release/ImSammyTTV/Panda-State?style=for-the-badge&color=3ba3ff&label=Download" alt="Latest release"></a>
  <a href="https://github.com/ImSammyTTV/Panda-State/releases"><img src="https://img.shields.io/github/downloads/ImSammyTTV/Panda-State/total?style=for-the-badge&color=35d07f&label=Downloads" alt="Downloads"></a>
  <img src="https://img.shields.io/badge/ESP32--C3-4%20boards-2f2f35?style=for-the-badge" alt="ESP32-C3, four boards: Panda Status P2, Panda Status, Panda Lux RGB, Panda RGB Controller">
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-MIT-00c46a?style=for-the-badge" alt="MIT license"></a>
  <a href="https://ko-fi.com/imsammyttv"><img src="https://img.shields.io/badge/Buy_me_a-drink-ff5e5b?style=for-the-badge&logo=kofi&logoColor=white" alt="Buy me a drink on Ko-fi"></a>
</p>

# Panda State

Open replacement firmware for BIQU's Panda light boards: the **Panda Status
P2**, the original **Panda Status**, the **Panda Lux RGB** and the **Panda RGB
Controller**. It does what stock does, then adds a real cool-down, 32 effects,
add-ons, Home Assistant, Klipper, linked bars, updates from GitHub and an open
API. One file runs on all four boards.

<p align="center"><img src="docs/hero.webp" alt="The bar's page following a print: preparing, printing, finished, cooling as the bed cools, then ready, with the page's glow taking the bar's colours" width="100%"></p>

## New in 1.0

- 🧭 **A guided first set-up**: board, Wi-Fi, printer and lights, one step at a time.
- 📦 **One file for every board.** The bar works out which board it is on.
- ✨ **A new page**, for computers and phones, with ready-made looks to start from.
- 🔎 **It finds Bambu Lab printers by itself**, so only the access code is left to type.
- 🚨 **Kinds of error**: a problem on the build plate, with the filament or AMS, or in the printer itself can each have its own look.
- 🔗 **Linked bars**: bars on several printers share one set of looks, and one can mirror another LED for LED.
- ⬆️ **Updates that can install themselves**, at a time you choose and never mid-print, if you turn that on.
- 🌐 **`pandastate.local`** on every board.

## Highlights

- 🔗 **Keeps stock's Wi-Fi and pairing**: nothing to retype after installing.
- 🖨️ **Bambu Lab or Klipper**: follows a Bambu printer over its LAN link (tested on an X2D; a P3C owner reports it works, with its 16-character serial), or any Klipper printer through Moonraker.
- 🌡️ **A real cool-down**: after a print the bar drains as the bed cools, and only then says *Ready*.
- 🎨 **Nine states, 32 effects**, each state with its own colours, speed, brightness and time limit.
- 🧩 **Add-ons**: the loaded filament's colour, how much is left on the spool, AMS dryness, a cleaning reminder, weather and more, from a [store](addons/store) in this repository.
- 🏠 **Home Assistant** over MQTT: the bar appears by itself as a light with sensors.
- 📶 **Its own hotspot** when Wi-Fi is lost, so you can always reach it.
- 🎵 **Music mode**, a **schedule** and an **open HTTP API**.

## Quick start

1. Download `panda-state-<version>.bin` from the [latest release](https://github.com/ImSammyTTV/Panda-State/releases/latest). It is the one file for every board in [Which boards](#which-boards).
2. Open the bar's page at `http://<bar address>/` (the stock app or your router shows the address), find the firmware update section, and upload the file.
3. The bar restarts into Panda State in a few seconds, still on your Wi-Fi and still paired, and its page walks you through the rest.

From then on it updates itself: **Firmware → Check for updates → Install**.

<p align="center"><img src="docs/setup.webp" alt="The four set-up steps on a phone: the board, with saving the stock firmware; Wi-Fi; a printer found on the network; and the lights, trying each state on the bar" width="100%"></p>
<p align="center"><sub>The first set-up. Step 1 offers to save the stock firmware before anything writes over it; step 4 tries each state on the bar.</sub></p>

**Finding the page.** Besides its address, the bar answers to
`http://pandastate.local` on every board. The name its stock firmware had keeps
working too, so a bookmark from stock still lands on it:

| Board | Also at |
|---|---|
| Panda Status P2 | `http://PandaStatusP2.local` |
| Panda Status (original) | `http://PandaStatusV1.local` |
| Panda Lux RGB | `http://PandaLuxRGB.local` |
| Panda RGB Controller | `http://PandaRGBController.local` |
| Any of them | `http://pandastatus.local` |

To give a bar a name of its own, set **Name on the network** under **Wi-Fi**.
Two bars on one network that both keep the default should each be given one,
as both want `pandastate.local`.

---

<a id="which-boards"></a>

<details>
<summary><b>🔌 Which boards</b></summary>
<br>

All four are ESP32-C3 boards from BIQU, and one file runs on all of them. The
pins differ, and the wrong pins on the wrong board is not something to guess
at, so the bar goes by what is already on it: the stock firmware it is
installed over names its board, and so does an earlier Panda State. It settles
this once, on its first start, remembers it, and the first set-up asks you to
check it.

| Board | LEDs | Status |
|---|---|---|
| **Panda Status P2** | 25 on GPIO 5, microphone, button | ✅ Made and tested on it |
| **Panda Status** (original) | WS2812 strip on GPIO 5, length set on the page | ✅ Works for an owner, on A1 Mini, P1S, P2S and P3C |
| **Panda Lux RGB** (PX and PX2) | 16 RGBW (WS2814) on GPIO 5, length set on the page | ✅ Works for an owner, on an X2D |
| **Panda RGB Controller** | Two 12 V RGB channels on PWM (GPIO 10/1/4 and 6/0/5) | 🧪 Not run on one yet |

**If the lights stay off,** set the board under **Firmware → Board model**.
Nothing needs installing again. A bar that does not know its board keeps its
settings and still answers at the `.local` name it had. If the page says the firmware it replaced is
for a board not in the table, don't pick one: use **Switch to the stock
firmware** instead. The bar will not let itself be set as an RGB Controller
when it has the P2's microphone chip, as that board's light outputs are the
P2's microphone pins.

**On the other three boards:**

- **Music mode** needs the P2's microphone.
- **The button** only does the 5-second hold for the hotspot.
- **The original Panda Status and the Lux** show the 25-LED picture stretched
  over however many LEDs the strip has (**LED options → LEDs on the strip**).
- **The RGB Controller** shows the bar's average colour on both channels, or
  with **Split the bar** the first half on channel 1 and the second on channel 2.
- **The Lux's white channel** is not used yet: its LEDs are RGBW and get four
  bytes each, but the white one is left off, so colours come from red, green
  and blue only.
- They install the same way, through stock's updater. Stock stays in the
  other slot only if those boards use the same two-slot layout as the P2, which
  is likely (same BIQU firmware family) but not checked.

The pins for those three were read out of BIQU's own firmware for each board
(the original Panda Status V1.0.3, the Lux RGB V1.0.0 and the RGB Controller
V1.0.2), not guessed. If you run it on an RGB Controller, an issue saying how it
went is very welcome.

**The other files in a release** (`panda-p2-custom-<v>.bin` and so on) are
copies of the same one, under the names bars on 0.7.32 and earlier look for
when they update themselves. You don't need them.

**Mounting on a Bambu Lab P3C:** [P3C Panda Status P2 bracket](https://makerworld.com/en/models/3805311-p3c-panda-status-p2-bracket)
on MakerWorld, by andk1987.

**Not supported: the Panda Vent.** Its board is a different chip (the original
ESP32, not a C3) and its main job is a motor, whose driver and end-stop sensing
would have to be worked out from its firmware before anything could safely move
it.

</details>

<details open>
<summary><b>📸 A tour of the page</b></summary>
<br>

The bar's lights come first, live, with four tiles for the printer, Wi-Fi,
firmware and Home Assistant. The glow behind the top of the page is the bar's
own picture. Every section below folds away, and a closed one still says how
things are. On a phone the page has four tabs, with the bar pinned at the top
of the other three:

<p align="center"><img src="docs/phone.png" alt="The page on a phone: the Bar, Looks, Add-ons and Settings tabs" width="100%"></p>

**What each state looks like.** Start from a ready-made look (Classic, Warm,
Neon or Quiet), then change any state: its colours, effect, speed, brightness
and how long it is shown. Each row plays its effect as the bar would. Switch a
state off and the bar skips it. Once you scroll down, a slim copy of the bar
stays at the top, so you see every change as you make it.

<p align="center"><img src="docs/looks.webp" alt="The states, with Printing opened: colour, the colour behind the fill, effect, speed, brightness and time limit, and the bar pinned at the top" width="100%"></p>

**Kinds of error** (Bambu Lab). A problem on the build plate, a filament or AMS
problem, and a fault in the printer itself can each have a look of their own.
Any other error uses the Error look. Klipper only says when the printer itself
has a fault.

<p align="center"><img src="docs/errors.png" alt="The Error state opened, with three kinds of error and a look for each" width="100%"></p>

**Add-ons and the store.** Something else on the bar when the printer has
nothing to say. Each card plays its add-on as the bar would.

<p align="center"><img src="docs/addons.webp" alt="The Add-ons section with the store: loaded filament, filament left, AMS dryness, time left, heating up and more" width="100%"></p>

**Other bars.** Link the bars on several printers and they share one set of
looks; one can mirror another's lights instead of its own.

<p align="center"><img src="docs/other-bars.png" alt="The Other bars section: two linked bars in step, mirroring, and finding bars on the network" width="100%"></p>

**Firmware.** Updates from GitHub, which bar is which, and what to do if
something is wrong.

<p align="center"><img src="docs/firmware.png" alt="The Firmware section: up to date, both firmware slots, the daily look for a release, installing it by itself and when, the board, installing a file, and the recovery tools" width="100%"></p>

<sub>Pictures from the virtual bar in `tools/virtual-bar`, with example names and addresses.</sub>

</details>

<details>
<summary><b>✨ Everything it does</b></summary>
<br>

- **Pairs with the printer by itself.** A bar paired on stock keeps its pairing
  **and** its Wi-Fi. Otherwise, under **Printer**, a Bambu printer the bar hears
  on your network is offered with **Use**, which fills in its address and serial
  number, so only the access code is left to type. The boxes are still there for
  a printer it cannot hear.
- **A real cool-down after a print.** Stock shows a finished print in its own
  green whatever you choose. Here the bar drains as the bed cools and only
  then says *Ready*, with the time and bed temperature you set. Or have it go
  back to idle as soon as the printer's door is opened after a print, on
  printers with a door sensor.
- **Nine states.** Idle, preparing, printing, paused, finished, cooling, ready,
  error and offline each get two colours, an effect, a speed, their own
  brightness, and a time limit after which the bar moves on. With *fill*, the
  second colour is the background of the unfilled part. *Preparing* covers what
  a print does before its first layer: on Bambu printers heating, levelling,
  vibration compensation and nozzle cleaning; on Klipper everything before the
  first extrusion. Switch a state off and the bar skips it: cooling off goes
  straight to green when a print ends, preparing off shows the printing look.
- **Ready-made looks.** Classic, Warm, Neon and Quiet set every state's colours
  in one go, with Undo. Anything you change after is yours.
- **Kinds of error.** Build plate, filament or AMS, and printer faults can each
  have their own look. **Error when the printer pauses for a problem**
  (Bambu Lab, off by default) shows a print stopped by a fault as an error
  rather than *paused*.
- **32 effects:** solid, breathe, fill, flash, chase, rainbow, gradient, waves,
  scroll, theatre, scanner, meteor, fire, twinkle, sparkle, rain, aurora,
  heartbeat, strobe, candle, ripple, stack, fade, plasma, lava, juggle, bounce,
  dissolve, fireworks, lightning, highlight and drip. **Try on the bar** shows
  any look for a few seconds.
- **Music mode.** A sound-level meter from the P2's microphone, with low,
  medium, high or auto sensitivity.
- **Schedule.** Dark or dimmed by the clock; the time comes from the internet.
- **Add-ons, with a store.** The colour of the filament in use (read from the
  AMS; on a dual-nozzle X2D or H2D from whichever nozzle is in use), how much is
  left on the spool, AMS dryness, the time left, heating up, the chamber warming,
  a maintenance reminder after 200 print hours, a countdown, weather, storm
  risk, air quality and prices. Pick from the [store](addons/store), upload a
  file of your own, or have any program on your network post to the bar. The
  bar keeps up to six, so switching is instant, with nothing to download. Tick
  **Take turns** on two or more and the bar moves between them, each for as
  long as you choose (10 seconds to 15 minutes).
- **Linked bars.** Under **Other bars**, link the bars on several printers and
  they share one set of looks, brightness, mode, schedule, add-on choices and
  cool-down. A change on any of them reaches the others. Each keeps its own
  Wi-Fi, printer, board, hotspot, Home Assistant and name. **Mirror another
  bar** shows a linked bar's lights LED for LED; if that bar goes quiet, the
  mirror shows its own until the other is back.
- **Updates from GitHub.** The bar finds the newest release here, checks it
  against the release's SHA256 checksums, and installs it on trial, filling in
  blue as it goes. It looks once a day and says so on the page. Turn on
  **Install it by itself** and it installs the release too, between the times
  you set (2 to 5 at night unless you change them) and only when nothing is
  printing. It never does that over the stock
  firmware: the first update is always yours, after the page has offered to
  save a copy.
- **Its own hotspot.** After a minute without Wi-Fi the bar starts its own
  network so you can fix its settings, and stops it once Wi-Fi is back. It can
  also stay on, with your own name and password.
- **Klipper as well as Bambu Lab.** Choose *Klipper (Moonraker)* under
  **Printer** and give its address: the bar asks Moonraker every two seconds for
  the job state, progress and bed temperature, and the same cool-down applies.
  A Moonraker API key is optional.
- **Home Assistant.** Give it your MQTT broker (the Mosquitto add-on, usually)
  and the bar appears under MQTT devices with no YAML: a light (on, off,
  brightness, colour and effect; *Follow the printer* hands it back), sensors for
  what it is showing, the print's progress and its Wi-Fi signal, and on the P2 a
  Mode select. Automations can publish `{"state":"printing","progress":42}` to
  `panda/<id>/state/set`. Switch off **Let other apps set the state** and the
  bar follows only the printer.
- **Other apps can drive it.** A home-automation system or script can post
  the printer's state; the bar follows it while it keeps posting.
- **Its own page**, for computers and phones, with a light and dark theme and
  its own colour and time pickers. It needs no internet itself; the store and
  updates come from GitHub.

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
| Stock firmware | V1.0.0, ESP-IDF v5.3.1 + ESP-ADF |

It works because:

1. **Nothing is locked.** No secure boot, no flash encryption, no firmware
   signing: the bar runs any valid ESP32-C3 image.
2. **Stock's own updater accepts it.** It writes a new image into the slot that
   is not running, so Panda State goes on over Wi-Fi and stock stays whole in
   the other slot.
3. **Every pin could be found** in stock's own set-up code.
4. **The printer talks openly on your network**, over MQTT with TLS (port 8883,
   user `bblp`, password = the access code). Its ~31 KB message each second is
   too big for this chip to hold beside a TLS session, so the firmware reads it
   as a stream and keeps only what it needs.

</details>

<details>
<summary><b>📥 Installing and updating, in detail</b></summary>
<br>

**First install, from the stock firmware.** Open `http://<bar address>/`, find
the firmware update section, and upload `panda-state-<version>.bin`. Or from a
terminal:

```sh
curl -X POST http://<bar address>/ota \
     -H "OTA-Type: ota_fw" \
     -H "Content-Type: application/octet-stream" \
     --data-binary @panda-state-<version>.bin
```

Check the file against the release's `SHA256SUMS.txt` first. The bar restarts
into it within a few seconds, joins the same Wi-Fi, keeps its pairing, and the
page opens the first set-up.

**Updating.** **Firmware → Check for updates → Install**, or let it install
by itself (see *Everything it does*). It refuses anything that does not match
the release's checksums, and restarts into it on trial. **Install file** still
takes a `.bin` you downloaded yourself; it turns away one of the per-board
files of 0.7.32 and earlier where that was made for another board, before
writing anything. Bars on 0.6.0 and 0.6.1 could not download: install 0.6.2
or later by hand once.

**Keeping stock.** Any update goes into the *other* slot, which replaces what is
there, stock included. To keep stock in it, update through stock instead:
press **Switch to the stock firmware**, then upload the new image through stock
as above. Or save a copy of stock first (step 1 of the set-up offers it, and
**Dump stock firmware** under **Firmware** does the same) and update the easy
way: the copy can be put back any time with **Install file**.

</details>

<details>
<summary><b>🛟 Staying safe</b></summary>
<br>

- **Two slots and a trial.** An update always goes into the slot that is not
  running. A new version that is not on Wi-Fi within 2 minutes, or crashes
  before then, hands the bar back to the old one by itself. With no Wi-Fi
  details to go on it starts its hotspot at once and waits 10 minutes for them.
  Until a version has passed, nothing can be installed over the other slot.
- **Checked downloads.** Every update must match the release's SHA256
  checksum, and HTTPS is checked against built-in root certificates, never
  skipped.
- **The hotspot.** After a minute without Wi-Fi (or a 5-second button hold) the
  bar starts `PandaP2-Setup` (`PandaState-Setup` on the other boards), password
  `panda` + the last six hex digits of its MAC (the page shows it). Join it and
  open `http://192.168.4.1/`. It cannot be switched off for good.
- **Microphone guard.** If starting the microphone ever brings the chip down,
  the next start leaves it off, so the bar stays reachable.
- **States that do not go on for ever.** Under each state, **Show it for** sets
  how long it is shown before the bar goes back to idle; idle and offline go
  dark instead. Handy for errors: a failed print stays "failed" on the printer
  until the next one starts.
- **A report for bug reports.** **Save a report** under **Firmware** downloads
  what the bar is doing and why, its settings, both firmware slots, why Wi-Fi
  last dropped, how much memory each part has had to spare, and a log of recent
  events that survives a restart or a crash, not a power cut. After a crash it also says where in
  the firmware the bar fell over. It holds no Wi-Fi name or password, access
  code, serial number or Home Assistant login. Attach it to a
  [new issue](https://github.com/ImSammyTTV/Panda-State/issues/new/choose).
- **Stock's settings are never written**, so going back to stock finds
  everything as it was.

</details>

<details>
<summary><b>↩️ Going back to the stock firmware</b></summary>
<br>

This project does not share BIQU's firmware. The way back is the copy of stock
your own bar already has:

- **Stock is in the other slot** after the first install, and stays there as
  long as you update through stock (see *Keeping stock* above). Press **Switch
  to the stock firmware** under **Firmware**.
- **A saved copy** (from step 1 of the set-up, or **Dump stock firmware**,
  ideally right after the first install) goes back with **Install file**, which
  writes it into the other slot. It is the stock firmware only, with no Wi-Fi
  password or printer code in it. The button is named for what it would save:
  once an update has written over stock it reads **Dump previous version**.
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
use it). `GET /api` returns the full list.

| Call | Body | What it does |
|---|---|---|
| `GET /api/status` | | Everything: what is showing and why, the printer (with the loaded filament and every AMS tray), microphone, clock, add-ons, linked bars, settings, the 25 LEDs |
| `GET /api/frame` | | Just the 25 LED colours, as 150 hex digits |
| `POST /api/state` | `{"state":"printing","progress":42}` | Another app saying what the printer is doing; repeat at least every 45 s |
| `POST /api/addon` | see below | A program saying what it wants shown |
| `POST /api/addonfile` | `{"url":"https://…"}`, `{"file":{…}}`, `{"use":"<id>"}`, `{"remove":true,"id":"<id>"}`, `{"maintenanceDone":true}` | An add-on the bar runs itself ([format](addons/store/README.md)). Each one added is kept (up to six; `library` in the status lists them) and `use` switches to a kept one without downloading; `remove` without an id removes the one running; the last starts a maintenance reminder's count again |
| `POST /api/config` | any subset of the settings | `brightness`, `mode`, `music.sensitivity`, `states.<state>.{colour,colour2,effect,speed,level,limit,on}`, `cool.{minutes,target}`, `schedule.{…}`, `time.{tz,zone}`, `addon.{show,when,rotate,every}`, `pauseError`, `order`, `reversed`, `glow` (false: unlit LEDs fully off), `doorEndsFinish` (back to idle when the door is opened after a print); `stripLength` (original Panda Status and Lux), `split` (RGB Controller) |
| `POST /api/preview` | `{"state":"cooling","progress":60,"seconds":8}` | Show a look for a few seconds |
| `POST /api/printer` | `{"ip":"…","serial":"…","code":"…"}` | Pair with a Bambu printer; `{"forget":true}` unpairs. The code is never sent back out |
| `POST /api/printer` | `{"type":"klipper","host":"…","port":7125,"key":"…"}` | Follow a Klipper printer through Moonraker; the key is optional and never sent back |
| `POST /api/ha` | `{"on":true,"host":"…","port":1883,"user":"…","password":"…","prefix":"homeassistant"}` | Home Assistant over MQTT; anything left out is kept, the password is never sent back |
| `POST /api/group`, `GET /api/group` | `{"add":"<address>"}`, `{"remove":"<id>"}`, `{"leave":true}` | Linked bars |
| `POST /api/mirror` | `{"id":"<linked bar's id>"}` or `{"id":""}` | Show a linked bar's lights instead of this one's |
| `GET /api/bars` | | Other Panda State bars on the network |
| `POST /api/update` | `{"check":true}`, `{"install":true}`, `{"auto":true}`, `{"self":true}`, `{"from":"02:00","to":"05:00"}` | Updates from GitHub: look, install, look once a day, install by itself and when |
| `POST /api/wifi` | `{"ssid":"…","password":"…"}` | Save Wi-Fi and restart to join it (no restart while a new version is on trial) |
| `GET /api/wifi/scan` | | Networks in range |
| `POST /api/ap` | `{"always":false,"ssid":"…","password":"…"}` | The hotspot |
| `POST /api/board` | `{"board":"p2\|status\|lux\|rgb"}` | Say which board this is, where the bar could not tell or has it wrong; it restarts |
| `POST /api/setup` | `{"step":2}`, `{"done":true}`, `{"again":true}` | The first set-up |
| `GET /api/log` | | A report for a bug report: version, state, settings and recent events, with nothing secret |
| `POST /api/slot`, `/api/reboot`, `/api/factory` | | Other slot; restart; clear settings |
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

`firmware/partitions.csv` is the stock table, unchanged, so stock and Panda
State can sit side by side. The image must stay under 1.94 MB.

**Trying the page without a bar.** `tools/virtual-bar/vbar.py` serves the real
page, pretends to follow a printer round its states, draws the strip with the
firmware's own effects, and links with real bars:

```sh
python3 tools/virtual-bar/vbar.py --page firmware/src/page.h --port 8080 --no-announce
```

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
