**Panda State** 1.1.0

Install it from the bar's own page: *Firmware → Check for updates → Install*. Your looks, Wi-Fi, printer pairing and add-ons are kept. A bar still on 0.7.32 or earlier installs `panda-state-1.1.0.bin` with *Firmware → Install file*.

## Fixes and changes since 1.0.0

- **New Wi-Fi is tried before it's kept.** If you give the bar a network it
  can't join, it goes back to the one it was on within about 30 seconds and
  the Wi-Fi section says why (network not found, or the password looks
  wrong). Before, a typo or a name typed into the wrong box took the bar off
  your network until you joined its hotspot.
- **The page checks the network name first.** If the bar can't see a network
  with that name, it asks before saving, and suggests the right one when only
  the capitals differ.
- **Follows your printer to a new address.** If your router gives a Bambu
  Lab printer a new address (after a new router or a power cut), the bar
  finds it by its serial number and moves with it, instead of saying
  *Printer not reachable* until you pair it again. It only does this once
  the old address has stopped answering for two minutes, and only for your
  own printer. Turn it off under *Printer* if you prefer.
- **Hidden networks in the first set-up.** The list of networks now ends
  with a row to type a name, and says *Hidden network* when one is in range.
  Before, a hidden network could only be joined from the Wi-Fi section,
  after skipping the set-up.
- **Go to your other bars from the top of the page.** Click the board's name
  at the top to see the other Panda State bars on your network and open one.
  A green dot means it was found just now; red means it was not found and
  did not answer at its last address. *Forget* takes an old one off the list.
- **A simple default hotspot password.** The bar's own hotspot now uses
  `pandastate` until you set your own under *Wi-Fi*, so you can always get
  back in without opening the case or finding the MAC address. If you keep
  the hotspot on all the time, the page suggests setting your own.
- **The page opens by itself on the hotspot.** Join the bar's hotspot and
  your phone or computer shows its page straight away, the way hotel Wi-Fi
  shows its sign-in page. The hotspot also stays steady now: while the bar
  was looking for a network that had gone, a phone kept losing the hotspot,
  and a scan dropped it too. The network list loads at once, from a scan the
  bar made before you joined.
- **Enter works in the page's fields.** It does what the card's main button
  does, such as Save and join or Pair.
- **The hotspot no longer clashes with home networks on 192.168.4.x.**
  Some routers hand out the same addresses as the bar's hotspot, and the bar
  could drop off your network while its hotspot was on. Now the hotspot moves
  to 10.42.0.1 while the bar is on such a network; the *Wi-Fi* card shows
  where it is.
- **Home Assistant switch.** The on/off switch now looks like every other
  switch on the page.
- **Icons on the home tiles.** Printer, Wi-Fi, Firmware and Home Assistant
  each show the same icon as the section they open.
- **Drop-down lists in the page's own style.** On a computer, lists open in
  the same look as the rest of the page, and the time zone list has a search
  box. Phones keep their own picker.
- **Smoother picture of the lights.** The page shows about ten pictures a
  second instead of five, and the lights and their glow glide from one to the
  next instead of stepping.
- **Snapmaker U1.** Choose *Klipper or Snapmaker U1* under Printer and give
  the U1's address. The bar shows it by name, follows the toolhead in use for
  the nozzle temperature, and knows the filament loaded in each of the four
  heads, so the looks that use the filament's colour work with it. Other
  Klipper printers with more than one toolhead also get the right nozzle.
- **PopStatus.** Panda State now runs on BIQU's PopStatus for the Snapmaker
  U1: all 27 LEDs, Music mode with its microphone, and the button. It knows
  it is a PopStatus from the firmware it replaces, and keeps following the U1
  that firmware was paired with. Not tried on a real PopStatus yet: an issue
  saying how it went is welcome.
- **Panda Aura.** Panda State now runs on BIQU's Panda Aura for the A1 and
  A1 mini: all its LEDs along the gantry, and the 9 beside them. It knows
  which Aura it is from the firmware it replaces, and keeps its Wi-Fi and the
  printer it was paired with. Its speaker stays quiet. Not tried on a real
  Aura yet: an issue saying how it went is welcome.
- **Now under the GPL-3.0.** From this version Panda State is free software
  under the GNU General Public License version 3 instead of MIT. Nothing
  changes for using it. Anything shared that is built from it has to keep the
  credit, the same licence and its source.
