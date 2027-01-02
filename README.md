<p align="center">
  <img src="assets/banner.svg" alt="Panda State: open firmware for BIQU's Panda light boards" width="100%">
</p>

<p align="center">
  <a href="https://github.com/ImSammyTTV/Panda-State/releases/latest"><img src="https://img.shields.io/github/v/release/ImSammyTTV/Panda-State?style=for-the-badge&color=3ba3ff&label=Download" alt="Latest release"></a>
  <a href="https://github.com/ImSammyTTV/Panda-State/releases"><img src="https://img.shields.io/github/downloads/ImSammyTTV/Panda-State/total?style=for-the-badge&color=35d07f&label=Downloads" alt="Downloads"></a>
  <a href="#boards"><img src="https://img.shields.io/badge/ESP32--C3-7%20boards-2f2f35?style=for-the-badge" alt="ESP32-C3, seven boards"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/License-GPL--3.0-00c46a?style=for-the-badge" alt="GPL-3.0 license"></a>
  <a href="https://ko-fi.com/imsammyttv"><img src="https://img.shields.io/badge/Buy_me_a-drink-ff5e5b?style=for-the-badge&logo=kofi&logoColor=white" alt="Buy me a drink on Ko-fi"></a>
</p>

# Panda State

Open replacement firmware for BIQU's Panda light boards: the **Panda Status
P2**, the original **Panda Status**, the **Panda Lux RGB**, the **Panda RGB
Controller**, the **PopStatus**, the **Panda Aura** and the **Creator Status**. It does what stock does, then adds a real cool-down, dozens of
effects, add-ons, Home Assistant, Klipper, updates from GitHub and an open API. It
also runs on your own ESP32 board with a light strip.

<p align="center"><img src="docs/hero.webp" alt="The bar's page on a computer, following a print from preparing to ready, and on a phone, where the bar is in Music mode" width="100%"></p>

## Highlights

- 🔗 **Pairs by itself**, keeping stock's Wi-Fi and printer.
- 🖨️ **Bambu Lab, Klipper, a Snapmaker U1 or a Creality K2.**
- 🌡️ **A real cool-down**: *Ready* only once the bed is cool.
- 🎨 **Over 30 effects** across nine states.
- 🎵 **Music mode**: eight styles in your own colours, shared across linked bars.
- 🔀 **Linked bars**: one look for all your printers, or mirror one bar on another.
- ✂️ **Segments**: split a strip into up to eight parts, each with its own effect.
- 🚨 **Error looks**: plate, filament and printer faults can each look different (Bambu Lab).
- 🧩 **Add-ons**: filament colour, spool left, weather and more.
- 🏠 **Home Assistant**, set up by itself.
- ⬆️ **One-click updates** from GitHub.

## Quick start

> **Keep a copy of stock first.** Installing Panda State leaves the stock firmware in the bar's other slot, but the *next* Panda State update writes over it. Before that, save it with *Save a copy* in the first set-up or *Firmware → Dump stock firmware*. More under [Back to stock](#back-to-stock).

1. Download the `panda-state` file from the [latest release](https://github.com/ImSammyTTV/Panda-State/releases/latest). It is the one file for every Panda board. Ignore the `panda-<board>-custom` files next to it: they are the same file under old names, only there so bars on 0.7.32 or earlier can update themselves.
2. Open the bar's page at `http://<bar address>/` (the stock app or your router shows the address), find the firmware update section, and upload the file.
3. The bar restarts into Panda State in a few seconds, still on your Wi-Fi and still paired, and its page walks you through the rest.

From then on it updates itself: **Firmware → Check for updates → Install**.

**Can't see a setting named here?** The page starts in *Simple*. The switch to *Advanced* is at the top of *Settings*, and shows the rest.

<p align="center"><img src="docs/setup.webp" alt="The first set-up on a phone: board, Wi-Fi, printer and lights" width="100%"></p>
<p align="center"><sub>The first set-up: board, Wi-Fi, printer and lights.</sub></p>

**Finding the page.** Besides its address, the bar answers to these names:

| Board | Address |
|---|---|
| Any board | `http://pandastate.local` |
| Panda Status P2 | `http://PandaStatusP2.local` |
| Panda Status (original) | `http://PandaStatusV1.local` |
| Panda Lux RGB | `http://PandaLuxRGB.local` |
| Panda RGB Controller | `http://PandaRGBController.local` |
| PopStatus | `http://PopStatus.local` |
| Panda Aura (A1) | `http://PandaAuraA1.local` |
| Panda Aura (A1 mini) | `http://PandaAuraA1mini.local` |
| Creator Status | `http://CreatorStatus.local` |

To use a name of your own, set *Name on the network* under *Wi-Fi*. The board's
own name above keeps working.

**Can't find the bar?**

- **Use its number.** Your router's app or page lists it as PandaState or espressif; type the number it shows (like `192.168.1.45`) into the browser. Phones, Android especially, often can't open `.local` names.
- **Join its hotspot.** If the bar can't reach your Wi-Fi, after a minute it starts `PandaP2-Setup` (`PandaState-Setup` on the other boards), password `pandastate`. Hold the button five seconds to start it by hand. The page opens by itself, or go to `http://192.168.4.1/`.
- **More than one bar?** `pandastate.local` only reaches one of them. A bar that finds another on its address says so under *Wi-Fi* and offers a free one, like `pandastate-2.local`. Open the others from the name at the top right, or *Other bars → Find bars*.

---

<a id="which-boards"></a>

<a id="boards"></a>
<details>
<summary><b>🔌 Boards</b></summary>
<br>

One file, the `panda-state` file, is built for all of BIQU's boards. The bar works out
which board it is from the firmware it replaces, and remembers it.

| Board | LEDs | Printers |
|---|---|---|
| **Panda Status P2** | 25, plus microphone and button | Tested on the X2D |
| **Panda Status** (original) | 25, length set on the page, plus microphone and button | Tested on the A1 mini, P1S, P2S and P3C |
| **Panda Lux RGB** (PX and PX2) | 16 RGBW, length set on the page | Tested on the X2D |
| **Panda RGB Controller** | Two 24 V RGB channels | Bambu Lab, Klipper |
| **PopStatus** | 27, plus microphone and button | Snapmaker U1 |
| **Panda Aura** (A1 and A1 mini) | 60 (A1) or 42 (A1 mini), plus 9 more | A1, A1 mini |
| **Creator Status** (for the Creality K2, K2 Pro and K2 Plus) | 24, 29 or 34, plus microphone and button | Tested on the K2 Pro |
| **Your own ESP32 or ESP32-C3 board** | A strip of any length, on a pin you choose | Bambu Lab, Klipper |

**Lights stay off?** Set the board under *Firmware → Board model*. Nothing needs
installing again.

**More or fewer LEDs than the table says?** Set your own number under *LED options →
Number of LEDs*. It is there on every board but the RGB Controller. A long
strip needs its own power: the original Panda Status takes 5V strips and gives them
about 1.5A at most.

**A strip in parts?** *LED options → Segments* splits it, and each part has an effect or a
music style of its own, or the bar: the same one up both sides of a printer, or one that
goes round a corner.

**Your own board** needs an ESP32-C3 or a classic ESP32 with at least 4 MB of flash, and a strip of
addressable LEDs: WS2812, WS2813, WS2815, WS2811, SK6812, WS2814 or COB, at 5V, 12V
or 24V, with or without white LEDs (which stay off for now). For a 5V WS2811 or COB strip,
choose WS2812.

1. **A blank board, or a classic ESP32 whatever is on it:** plug it into a computer, open the [install page](https://imsammyttv.github.io/Panda-State/) in Chrome or Edge, and press *Connect the board*. It erases what was there.
   **An ESP32-C3 that already runs WLED or similar** needs no cable: upload the `panda-state` file on its own update page. In WLED, tick *Ignore firmware validation* first if your version shows it.
2. Join the Wi-Fi network `PandaState-Setup` (password `pandastate`) and open `http://192.168.4.1/`.
3. Choose *My own board*, then the pin the strip's data wire goes to, the strip type and how many LEDs it has. If the board switches the strip's power through a relay, set that pin too.

On an ESP32-C3 the strip can go on GPIO 0 to 8, 10, 20 or 21. On a classic ESP32 it can go
on GPIO 1 to 5, 12 to 19, 21 to 23, 25 to 27, 32 or 33. Most ready-made strip controllers
have a classic ESP32 with the strip on GPIO 16; the guide of yours says. Give the strip the voltage it is made
for, and its own power if it is long. On a bare board, a 12V or 24V supply goes to the
strip only, with the grounds joined: more than 5V kills the board. Where one chip lights
several LEDs (WS2811, WS2814, COB), count the sections between the cut marks. If the
strip flickers on a bare board, its data wire needs a 5V level shifter. After that the
board updates from its own page like any bar. Other chips (S2, S3 or ESP8266) do not work yet.

**On a PopStatus,** if its stock updater turns the file down, it has less room
than the other boards and stays on its stock firmware: please open an issue.

**On a Panda Aura,** the speaker stays quiet: Panda State plays no sounds.

**On a Creator Status,** choose your printer under *LED options → Printer it fits*, so the right number of LEDs light.

**On the Lux and RGB Controller:** Music mode works while a bar
with a microphone (a Panda Status, P2, PopStatus or Creator Status) is linked to it, the button
only starts the hotspot, the RGB Controller shows the bar's colour on both
channels (or one half on each), and white on the Lux comes from its own white LEDs.

**A bar still on 0.7.32 or earlier** updates from its own page like any other:
each release also carries copies named `panda-<board>-custom` for
those bars. Or download the `panda-state` file and install it with
*Firmware → Install file*.

</details>

<details>
<summary><b>📸 Page tour</b></summary>
<br>

The bar's lights come first, live, with its brightness and what it follows under them, then tiles for the printer, Wi-Fi and firmware. Every section below folds away, and a closed one still says how things are.

**Simple or Advanced.** Simple is the essentials. Advanced shows every section and setting. A small *i* explains the settings that need it.

**What each state looks like.** Start from a ready-made look, then change any state: its colours, effect, speed, brightness and how long it is shown. Switch one off and the bar skips it. Once you scroll down, a slim copy of the bar stays at the top, so you see every change as you make it.

<p align="center"><img src="docs/looks.webp" alt="The states, with Printing opened: colour, effect, speed, brightness, and the bar pinned at the top" width="100%"></p>

**Kinds of error** (Bambu Lab). Give a problem on the build plate, a filament or AMS problem, or a fault in the printer itself a look of its own. Any other error uses the Error look. Klipper only says when the printer itself has a fault.

<p align="center"><img src="docs/errors.webp" alt="The Error state opened, with three kinds of error and a look for each" width="100%"></p>

**Firmware.** Look for a new release once a day and, if you like, install it by itself at a time you choose. There is *Save a report* for when something goes wrong, and *Advanced* adds both firmware slots, the board and installing a file.

<p align="center"><img src="docs/firmware.png" alt="The Firmware section: up to date, both firmware slots, installing by itself and when, the board, installing a file, and a report" width="100%"></p>

</details>

<details>
<summary><b>✨ Features</b></summary>
<br>

- **Pairing.** Keeps stock's Wi-Fi and printer, finds Bambu Lab printers on
  your network, or enter the printer's address, serial number and access code.
- **Cool-down.** The bar drains as the bed cools, then says *Ready*. Or it goes
  back to idle when the printer's door opens.
- **Nine states**, each with two colours, an effect, a speed, a brightness and
  a time limit. Switch one off to skip it, or start from a ready-made look.
- **Kinds of error.** Build plate, filament or AMS, and printer faults can each
  look different. With Klipper, only printer faults.
- **Over 30 effects**, from breathe and rainbow to fire, aurora and fireworks.
  *Try* shows any of them on the bar.
- **Music mode**: eight styles, from a meter to ripples and sparkles, in your own
  colours, all the time or only between prints. Linked bars share the sound out:
  each follows its own part, from the bass on the first to the highs on the last.
- **Segments**: a strip split into up to eight parts, each with the bar, an effect or a
  music style of its own.
- **Schedule**: dark or dimmed by the clock, or dark while a Bambu Lab
  printer's chamber light is off, if you turn that on.
- **Add-ons**: filament colour, spool left, filament dryness, time left, a cleaning
  reminder and more, from the [store](addons/store) or your own. Up to six,
  taking turns if you like.
- **Linked bars**: bars on several printers share one set of looks, and one can
  mirror another. A new bar offers to join your others while you set it up.
- **All your bars updated from one page**, one at a time, stopping if one fails.
- **Updates from GitHub**, checked and installed on trial, by itself at a time
  you choose if you turn that on.
- **Its own hotspot** when Wi-Fi is lost, so you can always reach it.
- **Home Assistant** over MQTT: a light and sensors, no YAML.
- **An open API** for your own apps.

**The button on the bar:** press once for the next music sensitivity, twice to
switch mode, hold five seconds for the hotspot.

</details>

<details>
<summary><b>🔧 Hardware</b></summary>
<br>

BIQU publish no source code or schematics, so everything was read out of the
stock firmware and checked on a working bar.

| | Panda Status P2 | Panda Status (original) | Panda Lux RGB |
|---|---|---|---|
| Chip | ESP32-C3, 2.4 GHz Wi-Fi | ESP32-C3, 2.4 GHz Wi-Fi | ESP32-C3, 2.4 GHz Wi-Fi |
| Flash | 4 MB: two firmware slots plus settings | 4 MB | 4 MB |
| LEDs | 25 WS2812-style, on GPIO 5 | 25 WS2812-style, on GPIO 5, sent green, red, blue | 16 RGBW, on GPIO 5, sent green, red, blue, white |
| White | Mixed from the colours | Mixed from the colours | LEDs of its own, 6000K, lit without the colours |
| Microphone | ES8311 | ES8311 | None |
| Button | GPIO 9 | GPIO 9 | GPIO 9 |
| Power | USB-C, plus a serial port for flashing and logs | USB-C, 5V 3A; the 3-pin PH2.0 strip output gives 1.5A at most (BIQU's figures) | 5V, 0.71A at most (BIQU's figure for the PX) |

It works because nothing is locked, stock's own updater accepts another image
(and keeps stock in the other slot), and the printer talks openly on your
network.

**Mounting on a P3C:** [bracket on MakerWorld](https://makerworld.com/en/models/3805311-p3c-panda-status-p2-bracket), by andk1987.

</details>

<details>
<summary><b>📥 Install and update</b></summary>
<br>

**First install.** Open `http://<bar address>/`, find the firmware update
section and upload the `panda-state` file. Or from a terminal, with the file's full name:

```sh
curl -X POST http://<bar address>/ota -H "OTA-Type: ota_fw" \
     -H "Content-Type: application/octet-stream" --data-binary @panda-state-<version>.bin
```

**Updating.** *Firmware → Check for updates → Install*. Every download is
checked against the release's checksums, and the bar goes back to the old
version by itself if the new one fails. Turn on *Install it by itself* and it
does this for you, at the time you set and never mid-print.

**Keeping stock.** An update replaces whatever is in the other slot, stock
included. Save a copy first (*Save a copy* in the first set-up, or *Dump stock
firmware* under *Firmware*), and you can put it back any time.

</details>

<details>
<summary><b>🛟 If something goes wrong</b></summary>
<br>

- **Two slots and a trial.** A new version that crashes, or isn't on Wi-Fi
  within 2 minutes, hands the bar back to the old one.
- **A weak power supply.** If the power dips and restarts the bar three times, with
  less than a day of running between them, it dims its lights to 35% (and to 12% if
  that is not enough) and its page says so. Try another supply or cable, then press
  *Full brightness*.
- **Its own hotspot.** After a minute without Wi-Fi, or a 5-second button hold,
  the bar starts `PandaP2-Setup` (`PandaState-Setup` on the other boards).
  Join it with the password `pandastate` (unless you set your own). The page
  opens by itself; if it doesn't, open `http://192.168.4.1/`. While the bar is also on a home network that uses
  192.168.4.x, it moves to `http://10.42.0.1/`.
- **A way back from nothing.** A bar that was wiped over USB can be started again
  from the [install page](https://imsammyttv.github.io/Panda-State/). It puts Panda
  State on it, not the stock firmware, so only use it on a bar that has neither.
- **Checked downloads.** Every update must match the release's checksums,
  over properly checked HTTPS.
- **Never over stock by itself.** *Install it by itself* waits while the stock
  firmware is in the other slot, so it is never written over without you.
- **Stock's settings are never touched**, so going back finds everything as it
  was.
- **Reports with nothing secret in them.** *Save a report* downloads what the
  bar is doing and what went wrong lately, to attach to a GitHub issue, with no
  passwords, codes or serial numbers.

</details>

<a id="back-to-stock"></a>
<details>
<summary><b>↩️ Back to stock</b></summary>
<br>

This project doesn't share BIQU's firmware; the way back is the copy your own
bar already has.

- **Switch to the stock firmware** on the page, while stock is still in the
  other slot.
- **Put back a saved copy** (*Save a copy* or *Dump stock firmware*) with
  *Install file*.
- **Restore a full USB backup** made before the first install:
  `esptool.py --baud 115200 write_flash 0 backup.bin`. Keep that backup to
  yourself: it holds your Wi-Fi password and printer access code.

</details>

<details>
<summary><b>🧑‍💻 API</b></summary>
<br>

JSON in and out, no sign-in, like stock. `GET /api` lists every call.

| Call | What it does |
|---|---|
| `GET /api/status` | Everything: what is showing and why, the printer, settings, the LEDs |
| `GET /api/frame` | The LED colours, as hex |
| `POST /api/state` | Say what the printer is doing: `{"state":"printing","progress":42}` (repeat every 45 s) |
| `POST /api/addon` | A program saying what to show (see *Add-ons*) |
| `POST /api/addonfile` | Add, pick or remove an add-on file |
| `POST /api/config` | Change any settings, e.g. `{"brightness":80}` |
| `POST /api/preview` | Show a look for a few seconds |
| `POST /api/printer` | Pair with a Bambu printer, or follow Klipper |
| `POST /api/ha` | Home Assistant over MQTT |
| `POST /api/update` | Check for and install updates; `{"self":true,"from":"02:00","to":"05:00"}` installs by itself |
| `POST /api/wifi`, `GET /api/wifi/scan` | Wi-Fi |
| `POST /api/power` | Full brightness again after a weak supply: `{"full":true}` |
| `POST /api/board` | Say which board this is |
| `GET /api/log` | A report, with nothing secret |

Passwords and access codes are never sent back out. States: `idle`,
`preparing`, `printing`, `paused`, `finished`, `cooling`, `ready`, `error`, `off`.

</details>

<details>
<summary><b>🧩 Add-ons</b></summary>
<br>

**As a file** the bar runs itself: see the [store's README](addons/store/README.md).

**As a program** on your network: post what to show, and keep posting. A post
lapses after its `ttl` seconds, so a program that stops is dropped by itself.

```sh
curl -X POST http://<bar address>/api/addon -H "content-type: application/json" \
     -d '{"id":"demo","name":"Demo","meters":[{"value":63,"colour":"#D97757"}]}'
```

You can also send a `look` or a `frame` of 25 colours. `addons/meter.py` turns
any command that prints 0 to 100 into a meter.

</details>

<details>
<summary><b>🛠️ Build from source</b></summary>
<br>

PlatformIO (`espressif32@6.9.0`):

```sh
cd firmware
pio run    # .pio/build/panda/firmware.bin, for every board
```

</details>

<details>
<summary><b>🔒 Privacy</b></summary>

<br>

The bar talks to your printer and, for updates and the add-on store, to GitHub. Nothing else, unless you choose to count it.

**Crash and usage reports** are off until you choose. The page asks once, with *No thanks* and *Share reports* side by side, and *Firmware → Share crash and usage reports* changes it any time. They are there to find and fix crashes, and to test new releases on the boards and printers people really use. If you say yes, once a day the bar sends these to `app-data.imsammy.com`, and only these:

- a random ID made on the bar (not from its MAC address), so it is only counted once
- the board, how Panda State worked it out, and the firmware version
- why it last restarted (power on, restart, crash, froze, power dipped), and how many crashes since the last report
- for the last crash: its type, the part of the firmware that was running, a few code addresses, the build, roughly how long it had been running (under a minute, an hour, a day, or longer) and the free memory, rounded
- which features are on: music mode, Home Assistant, an add-on, installing updates by itself (on or off only)
- the printer model: for a Bambu printer, from the first three characters of its serial number (the serial itself is never sent); for one on Klipper, a model from Panda State's own list if the bar can tell which it is, or just "Klipper" (the printer's network name is only read on the bar, and never sent)

Nothing about you, your Wi-Fi or your network, and nothing you type in. The time of day it sends is random, so it says nothing about your day.

- **Why:** to find and fix bugs, and to know which boards and printers to test on. Never sold, never published, never shared, and nothing else is done with it.
- **On what basis:** your choice to share. Turning it off sends one last message that deletes this bar's record.
- **Where:** a server in Sydney, Australia, run by the author. The address a report comes from is not stored; it is only held in memory for a few minutes to stop floods.
- **How long:** a bar not heard from in 90 days is dropped. Day-by-day totals are kept, with no IDs in them.
- **Your control:** *Firmware → See exactly what is sent* shows everything the bar shares, and turning sharing off deletes this bar's record straight away. Privacy laws where you live may give you further rights over it.

</details>

---

## Special thanks

A special thank you to **BIQU** for providing sample boards to
help with testing this project.

## Disclaimer

**Unofficial**: an independent project, not an official product of BIQU or BigTreeTech.

Provided **as is**, with no warranty. Installing it may void your warranty or
leave a device unusable, and **the authors accept no liability** for any damage,
loss or failed prints that follow.

BIQU, Bambu Lab, Klipper, Snapmaker, Home Assistant and the product names used
here are trademarks of their owners.

## Licence

Panda State is copyright © 2026–2027 ImSammy ([imsammy.com](https://imsammy.com)). The firmware,
its page and the add-on script are free software under the
[GNU General Public License version 3](LICENSE): use them, change them and share them, and
anything you share that is built from them keeps this credit, the same licence and its
source.
