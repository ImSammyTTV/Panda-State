**Panda State** 1.0.0

On 0.6.2 or later, install it from the bar's own page: *Firmware → Check for updates → Install*. Your looks, Wi-Fi, printer pairing and add-ons are kept.

## A note from me

1.0 is the biggest release yet. The page was rebuilt from top to bottom, and one file now runs on four boards, with each board's pins read out of BIQU's own firmware. All of it was tested on my own bar before it went out. It has taken 39 releases since November to get here.

Thank you to everyone who opened an issue, and to the owners who tried it on the original Panda Status and the Panda Lux RGB and told me how it went. That's how those boards made it in.

If something doesn't work, please [open an issue](https://github.com/ImSammyTTV/Panda-State/issues/new) and attach the file from *Save a report* under *Firmware*. It shows me what the bar was doing.

## New

- **A first set-up guide.** The page walks a new bar through four steps: the board, Wi-Fi, the printer and the lights. On the first step it offers to save a copy of the stock firmware before any update writes over it. On the last you pick a ready-made look, try each state on the bar, and set dark hours. *Firmware → First set-up → Run it again* starts it over.
- **A new page.** Redone from top to bottom, for computers and phones. On a phone it has four tabs (Bar, Looks, Add-ons, Settings), with the bar's lights pinned at the top of the other three. Every section of Settings is laid out the same way, and the page has its own colour picker. The glow behind the top of the page is the bar's own lights, blurred.
- **One file for every board.** The bar works out which board it is on at start-up. If it cannot tell, it keeps its settings and asks on the page. *Firmware → Board model* shows what it decided, and changes it.
- **Kinds of error** (Bambu Lab). A problem on the build plate, with the filament or AMS, or in the printer itself can each have its own look, played in a small strip beside it. Any other error uses the Error look. Klipper tells filament and printer faults apart, not build plate ones.
- **Ready-made looks.** Classic, Warm, Neon and Quiet set every state at once, with *Undo* in case you liked yours better.
- **Updates that install themselves**, if you want. Under *Firmware*, turn on *Install it by itself* and set when (02:00 to 05:00 unless you change it). A new release is installed at that time, and only when nothing is printing. It never writes over the stock firmware by itself, and a release that will not start is undone as any update is.
- **At `pandastate.local` on every board.** That is the bar's address unless you give it a name of your own. The name it had before (`PandaStatusP2.local` and the rest, and `pandastatus.local`) keeps working, so bookmarks still land on it.
- **It finds Bambu Lab printers itself.** Under *Printer*, a printer the bar hears on your network is offered with *Use*, which fills in its address and serial number, so only the access code is left to type. The boxes are still there for a printer it cannot hear.
- **Bars kept in step.** Under *Other bars*, link the bars on several printers and they share one set of looks, brightness, mode, schedule, add-on choices and cool-down. A change on any of them reaches the others. Each keeps its own Wi-Fi, printer, board, hotspot, Home Assistant and name.
- **Mirror another bar.** A linked bar can show another's lights, LED for LED, in place of its own. If that bar goes quiet, it shows its own until the other is back. Each bar chooses for itself.
- **Turn away other apps.** Under *Home Assistant*, switch off *Let other apps set the state* and the bar follows only the printer.
- **The printer's model** is asked of the printer, rather than worked out from its serial.
- **Bug reports** have an issue form, and *Save a report* now includes what the lights show and why, both firmware slots, Wi-Fi drops, and where the bar fell over if it ever does.

## Changed

- Secure downloads (updates, add-ons) take about a third less memory, and wait for room rather than run the bar short.
- The page no longer stalls for a few seconds with it open on more than one device: the bar now holds up to 12 waiting connections, where it held 4.
- The bar refuses to be set as a Panda RGB Controller when it has the P2's microphone chip, since that board's light outputs are the P2's microphone pins.

## Good to know

- Finding printers and mirroring use your local network: a printer's announcements on UDP port 2021, and bar-to-bar frames on UDP port 21330. A network that keeps devices apart (a guest network, some mesh or VLAN set-ups) stops them, and the bar falls back to typing the printer's details or to its own lights.
- Two bars on one network that both keep the default name both want `pandastate.local`. Give each its own name under *Wi-Fi → Name on the network*.
- Linking and mirroring work between bars on 1.0 or later.
- **The last release with a file for each board.** From the next release on there is only `panda-state-<version>.bin`, which 1.0 looks for. A bar on 0.7.32 or earlier then finds nothing to install under *Check for updates*: install 1.0 first, or download the newest `panda-state-<version>.bin` and use *Firmware → Install file*.
- *Install it by itself* goes by the bar's clock, which it sets from the internet. While stock is in the other slot it only says a release is there, and leaves installing to you.

## Files

| File | |
|---|---|
| `panda-state-1.0.0.bin` | The firmware, for every board |
| `panda-p2-custom-1.0.0.bin`, `panda-status-custom-1.0.0.bin`, `panda-lux-custom-1.0.0.bin`, `panda-rgb-custom-1.0.0.bin` | Copies of the same file, under the names bars on 0.7.32 and earlier look for when they update themselves. No need to download them. This is the last release with them. |
| `SHA256SUMS.txt` | Checksums; the bar's own updater reads this file |

---

<sub>Unofficial and not made by BIQU / BigTreeTech or Bambu Lab. Made and tested on the Panda Status P2; owners report the original Panda Status and Panda Lux RGB work, and the Panda RGB Controller has not yet been run on that hardware. Use entirely at your own risk; see the README's disclaimer.</sub>
