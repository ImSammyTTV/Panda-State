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
