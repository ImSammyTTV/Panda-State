/* Copyright (C) 2026 ImSammy (imsammy.com). Free software under the GNU General Public License version 3
   (SPDX-License-Identifier: GPL-3.0-only); see LICENSE. */
/* Puts Panda State on a blank ESP32 or ESP32-C3 board over USB, from Chrome or Edge on a computer.

   The firmware is the file a board of that chip updates itself with, checked against the list beside it: for the ESP32-C3 the
   release's own panda-state-<version>.bin and SHA256SUMS.txt, for the ESP32 the ones kept here. A bar already has what that file does not hold: the program that starts the chip, the table of where things
   are kept, and the note of which slot to start. A blank board gets those three from beside this page.

   The talking to the chip is Espressif's own esptool-js, one pinned version, refused if it is not byte for byte that one. */

const RELEASES = 'https://raw.githubusercontent.com/ImSammyTTV/Panda-State/main/releases/';
const TOOL = {url: 'https://cdn.jsdelivr.net/npm/esptool-js@0.7.1/bundle.js', integrity: 'sha256-1qSwt8m3R6c3DPqXYWSpYvVjMtX6p8O0XNuVoqix1FY='};
const PLACES = [
  {name: 'partitions.bin', at: 0x8000, integrity: 'sha256-2/2meDh21x+j0yq9qn8ka6Nn6lmaWIHTU/vo4z98JOI='},
  {name: 'boot_app0.bin', at: 0xC000, integrity: 'sha256-+UxdeGp6j6sGrF0Q4zvzdxGmaXY23AN1WeoZzEEKF/A='},
];
const APP_AT = 0x10000, TABLE_AT = 0x8000;
/* The chips there is a Panda State for: where its file and the list with its checksum are, what it is called, the first release that has it, and the program that starts the
   chip, which an ESP32 looks for 4 KB in. The rest is the same on both. */
const CHIPS = {
  'ESP32-C3': {from: RELEASES, list: 'SHA256SUMS.txt', file: 'panda-state-', needs: '1.6.0', start: {name: 'bootloader.bin', at: 0x0, integrity: 'sha256-QcPlfplC3pj93/GooKLnK8crJcNuNU57gTDRFmYtZFE='}},
  'ESP32': {from: 'install/', list: 'esp32.txt', file: 'panda-esp32-', needs: '1.7.0', start: {name: 'bootloader-esp32.bin', at: 0x1000, integrity: 'sha256-PSNKdHH2ewE2htq9Te58H6kVyZKEY2FqlLySl6zxq/g='}},
};
let chip = 'ESP32-C3';
/* The makers of the USB chips on these boards: Espressif, WCH, Silicon Labs, FTDI, Prolific. Anything else in the list is not a board. */
const USB = [0x303a, 0x1a86, 0x10c4, 0x0403, 0x067b].map(usbVendorId => ({usbVendorId}));
const AP = {name: 'PandaState-Setup', password: 'pandastate', page: 'http://192.168.4.1/'};
const README = 'https://github.com/ImSammyTTV/Panda-State#quick-start';

const $ = id => document.getElementById(id);
const esc = s => String(s).replace(/[&<>"]/g, c => ({'&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;'}[c]));

/* ---------------------------------------------------------------- strip -- */
/* 25 LEDs and the glow behind the card, drawn from one picture, as on the bar's own page. */
const LEDS = 25, strip = $('strip'), glow = $('glow').getContext('2d');
const still = matchMedia('(prefers-reduced-motion: reduce)');
for (let i = 0; i < LEDS; i++) strip.appendChild(document.createElement('i'));
const BRAND = [[255, 106, 0], [255, 214, 10], [52, 199, 89], [0, 168, 255], [191, 90, 242]];
const BLUE = [59, 130, 246], GREEN = [53, 208, 127], RED = [255, 90, 90];
let look = 'idle', filled = 0;   // idle, search, fill, done or bad; filled is 0 to 1
const mix = (a, b, k) => a.map((v, i) => v + (b[i] - v) * k);
function ledAt(i, t) {
  if (look === 'done') return [GREEN, 0.75 + 0.25 * Math.sin(t / 900 + i / 5)];
  if (look === 'bad') return [RED, 0.55];
  if (look === 'fill') {
    const lit = filled * LEDS - i, head = (t / 100) % (LEDS + 6) - 3;   // ten LEDs a second, as the bar shows its own updates
    const level = lit >= 1 ? 0.7 : lit > 0 ? Math.max(lit, 0.2) * 0.7 : 0.1;
    return [BLUE, i < filled * LEDS ? level + 0.3 * Math.max(0, 1 - Math.abs(i - head) / 3) : level];
  }
  if (look === 'search') {
    const span = LEDS - 1, at = Math.abs((t / 45) % (2 * span) - span);
    return [BLUE, Math.max(0.1, 1 - Math.abs(i - at) / 4)];
  }
  const p = ((i / LEDS + t / 14000) % 1) * BRAND.length, k = Math.floor(p);
  return [mix(BRAND[k], BRAND[(k + 1) % BRAND.length], p - k), 0.8];
}
let drawnAt = -1e9;
function draw(t) {
  if (!document.hidden && t - drawnAt > 40) {
    drawnAt = t;
    const px = glow.createImageData(LEDS, 1);
    [...strip.children].forEach((el, i) => {
      const [rgb, level] = ledAt(i, still.matches ? 0 : t), c = rgb.map(v => Math.round(v * level));
      el.style.background = `rgb(${c})`;
      el.style.color = level > 0.2 ? `rgb(${c})` : 'transparent';
      px.data.set([...c, 255], i * 4);
    });
    glow.putImageData(px, 0, 0);
  }
  requestAnimationFrame(draw);
}
requestAnimationFrame(draw);

/* --------------------------------------------------------------- screens -- */

const ICON = {
  ok: '<svg viewBox="0 0 20 20"><path d="M4 10.5l4 4 8-9"/></svg>',
  no: '<svg viewBox="0 0 20 20"><path d="M6 6l8 8M14 6l-8 8"/></svg>',
  chip: '<svg viewBox="0 0 24 24"><rect x="7" y="7" width="10" height="10" rx="2"/><path d="M10 3v4M14 3v4M10 17v4M14 17v4M3 10h4M3 14h4M17 10h4M17 14h4"/></svg>',
  usb: '<svg viewBox="0 0 24 24"><path d="M9 3v5M15 3v5M6 8h12v4a6 6 0 0 1-12 0zM12 18v3"/></svg>',
  mind: '<svg viewBox="0 0 24 24"><path d="M12 8v5M12 16.5v.01M12 3l9.5 17h-19z"/></svg>',
};
const icon = (name, kind = '') => `<span class="ic ${kind}" aria-hidden="true">${ICON[name] || esc(name)}</span>`;
const item = (ic, title, text) => `<div class="item">${ic}<span class="sn"><b>${title}</b><span>${text}</span></span></div>`;
const row = (k, v) => `<div class="row"><span>${esc(k)}</span><b>${esc(v)}</b></div>`;
const STEPS = ['Get ready', 'Check', 'Install', 'Set up'];

/* One screen: its step, words, strip and buttons. Buttons are [text, what it does, kind]. */
function show({step, title, sub = '', leds, body = '', note = '', back, next, colour = 'var(--c)'}) {
  $('prog').innerHTML = STEPS.map((_, i) => `<i${i < step ? ' class="on"' : ''}></i>`).join('');
  $('prog').style.color = colour;
  $('step').textContent = `Step ${step} of ${STEPS.length} \u00b7 ${STEPS[step - 1]}`;
  $('title').textContent = title;
  $('sub').textContent = sub;
  $('body').innerHTML = body;
  $('note').textContent = note;
  look = leds;
  for (const [id, b] of [['back', back], ['next', next]]) {
    const el = $(id);
    el.hidden = !b;
    el.disabled = false;
    if (b) { el.textContent = b[0]; el.onclick = b[1]; }
    if (id === 'next') el.className = 'go' + (b && b[2] ? ' ' + b[2] : '');
  }
}
function moved() { window.scrollTo(0, 0); $('title').focus({preventScroll: true}); }   // a new screen: read from its title

/* Android has the same way in, but almost no phone lists a USB board through it. */
const canSerial = 'serial' in navigator && !/Android/.test(navigator.userAgent);
let version = '', sums = '';

function start(note = '') {
  release();
  show({
    step: 1, leds: 'idle', title: 'Install Panda State',
    sub: 'For an ESP32 or ESP32-C3 board with a light strip, or a bar that has been wiped.',
    body: '<div class="list">'
      + item(icon('chip'), 'An ESP32 or ESP32-C3 board', 'With at least 4 MB of flash')
      + item(icon('usb'), 'A USB cable that carries data', 'Some only charge')
      + item(canSerial ? icon('ok', 'good') : icon('no', 'bad'), 'Chrome or Edge on a computer', canSerial ? 'This browser works' : 'This browser cannot reach a USB board. Open this page in one of those.')
      + '</div>'
      + `<div class="box warn">${icon('mind')}<span class="sn"><em>HAVE A WORKING PANDA BAR?</em><b>Don\u2019t use this page</b><span>It erases everything, the stock firmware too. <a href="${README}">Install from the bar\u2019s own page</a> and the stock firmware stays on it.</span></span></div>`,
    note,
    next: ['Connect the board', connect],
  });
  $('next').disabled = !canSerial;
}

function failed(title, why, tips = []) {
  const lines = log.join('\n');
  release();
  show({
    step: 1, leds: 'bad', colour: 'var(--bad)', title,
    body: `<div class="box bad">${icon('no', 'bad')}<span class="sn"><span>${esc(why)}</span></span></div>`
      + (tips.length ? '<div class="list">' + tips.map((t, i) => `<div class="item">${icon(String(i + 1))}<span class="sn"><span>${t}</span></span></div>`).join('') + '</div>' : '')
      + (lines ? `<details><summary>Details for a bug report</summary><pre>${esc(lines)}</pre></details>` : ''),
    back: ['Back', () => { start(); moved(); }], next: ['Try again', connect],
  });
  moved();
}

/* ---------------------------------------------------------------- files -- */

const hex = buf => [...new Uint8Array(buf)].map(b => b.toString(16).padStart(2, '0')).join('');
class Trouble extends Error {}   // said to the owner as it stands

async function get(url, what, integrity) {
  let data = null;
  try {
    const r = await fetch(url, integrity ? {integrity, cache: 'no-cache'} : {cache: 'no-cache'});
    if (r.ok) data = new Uint8Array(await r.arrayBuffer());   // in here too: a line that drops part way ends in this
  } catch { /* said below */ }
  if (!data) throw new Trouble(`Could not download ${what}. Check this computer is online, then try again.`);
  return data;
}
/* Which release is the newest: the checksum list names its file. */
async function findVersion() {
  const {from, list, file, needs} = CHIPS[chip], text = new TextDecoder().decode(await get(from + list, 'the release list'));
  const m = new RegExp(`^([0-9a-f]{64}) [ *]${file}(\\d+\\.\\d+\\.\\d+)\\.bin\\s*$`, 'm').exec(text);
  if (!m) throw new Trouble('The release list could not be read. Try again in a few minutes.');
  if (m[2].localeCompare(needs, 'en', {numeric: true}) < 0) throw new Trouble(`This board needs Panda State ${needs}, which is not out yet. Try again in a few minutes.`);
  [, sums, version] = m;
  $('ver').textContent = version;
  $('ver').hidden = false;
}
async function getFiles() {
  await findVersion();
  const small = [CHIPS[chip].start, ...PLACES];
  const [app, ...parts] = await Promise.all([
    get(`${CHIPS[chip].from}${CHIPS[chip].file}${version}.bin`, 'Panda State'),
    ...small.map(p => get('install/' + p.name, 'the start-up files', p.integrity)),
  ]);
  if (hex(await crypto.subtle.digest('SHA-256', app)) !== sums) throw new Trouble('The download did not match the release\u2019s checksum, so it was not used. Try again in a few minutes.');
  return [...small.map((p, i) => ({data: parts[i], address: p.at})), {data: app, address: APP_AT}];
}
let toolPromise = null;
function getTool() {
  toolPromise ||= (async () => {
    const code = await get(TOOL.url, 'the flashing tool', TOOL.integrity);
    return import(URL.createObjectURL(new Blob([code], {type: 'text/javascript'})));
  })();
  toolPromise.catch(() => { toolPromise = null; });   // a failed download is tried again next time
  return toolPromise;
}

/* MD5, which the chip itself uses to say what it now holds: the browser has no MD5 of its own. */
const S = [7, 12, 17, 22, 5, 9, 14, 20, 4, 11, 16, 23, 6, 10, 15, 21];
const K = Array.from({length: 64}, (_, i) => Math.floor(Math.abs(Math.sin(i + 1)) * 2 ** 32) | 0);
export function md5(data) {
  const size = data.length, padded = new Uint8Array(((size + 8 >> 6) + 1) * 64), view = new DataView(padded.buffer);
  padded.set(data);
  padded[size] = 0x80;
  view.setUint32(padded.length - 8, size * 8 >>> 0, true);
  view.setUint32(padded.length - 4, Math.floor(size / 2 ** 29), true);
  let [a0, b0, c0, d0] = [0x67452301, 0xefcdab89 | 0, 0x98badcfe | 0, 0x10325476];
  const m = new Int32Array(16);
  for (let at = 0; at < padded.length; at += 64) {
    for (let i = 0; i < 16; i++) m[i] = view.getInt32(at + i * 4, true);
    let [a, b, c, d] = [a0, b0, c0, d0];
    for (let i = 0; i < 64; i++) {
      const r = i >> 4;
      let f = r === 0 ? (b & c) | (~b & d) : r === 1 ? (d & b) | (~d & c) : r === 2 ? b ^ c ^ d : c ^ (b | ~d);
      const g = r === 0 ? i : r === 1 ? (5 * i + 1) & 15 : r === 2 ? (3 * i + 5) & 15 : (7 * i) & 15;
      f = (f + a + K[i] + m[g]) | 0;
      const s = S[r * 4 + (i & 3)];
      [a, d, c, b] = [d, c, b, (b + (f << s | f >>> 32 - s)) | 0];
    }
    a0 = (a0 + a) | 0; b0 = (b0 + b) | 0; c0 = (c0 + c) | 0; d0 = (d0 + d) | 0;
  }
  const out = new DataView(new ArrayBuffer(16));
  [a0, b0, c0, d0].forEach((v, i) => out.setInt32(i * 4, v, true));
  return hex(out.buffer);
}

/* ---------------------------------------------------------------- board -- */

let loader = null, transport = null, writing = false, busy = false, log = [];
const terminal = {
  clean() {},
  write() {},
  /* Kept for a bug report, without the board's own address. */
  writeLine(line) { if (!/\bMAC\b/i.test(line) && !/^Writing at/.test(line)) { log.push(String(line)); log = log.slice(-60); } },
};
const wait = ms => new Promise(r => setTimeout(r, ms));
/* The port is let go whenever a board is done with, so the next try, or another program, can have it. A board that was
   pulled out may never let go by itself, so that is not waited for long. */
let letGo = Promise.resolve();
function release() {
  const t = transport;
  loader = transport = null;
  writing = false;
  if (t) letGo = Promise.race([restart(t).catch(() => {}).then(() => t.disconnect()).catch(() => {}), wait(2500)]);
  return letGo;
}
/* Out of the loader and into whatever is on the board: a pulse on the reset line. (The library's own hard reset lets the line
   go without having pulled it.) Not every board is wired for it, so the page also says to plug it in again. */
async function restart(t) {
  await t.setDTR(false);
  await t.setRTS(true);
  await wait(150);
  await t.setRTS(false);
}
/* The library does not notice a board that is pulled out: it waits for the answer until its time is up, two minutes for an
   erase. So every wait for an answer also ends when the browser says the board is gone. */
function watch(port, t) {
  const gone = new Promise((_, no) => port.addEventListener('disconnect', () => no(new Error('The board was unplugged')), {once: true}));
  gone.catch(() => {});
  const read = t.read.bind(t);
  t.read = ms => Promise.race([read(ms), gone]);
}
addEventListener('beforeunload', e => { if (writing) e.preventDefault(); });

/* What a slot holds: the name and version its firmware gives itself, or that it is Panda State. */
function firmwareIn(raw) {
  const v = new DataView(raw.buffer, raw.byteOffset, raw.byteLength), text = (at, n) => new TextDecoder().decode(raw.slice(at, at + n)).replace(/\0.*$/s, '');
  if (raw.length < 0x200 || raw[0] !== 0xe9 || v.getUint32(0x20, true) !== 0xabcd5432) return null;
  const tag = /PANDA-STATE-(?:IMAGE|BOARD):[a-z0-9]+;(\d+\.\d+\.\d+)/.exec(new TextDecoder('latin1').decode(raw));
  const project = text(0x50, 32);
  if (tag) return {kind: 'panda', name: 'Panda State ' + tag[1]};
  if (/^(panda_|u1_status_|creator_status_)/.test(project)) return {kind: 'stock', name: `Stock firmware (${project})`};
  return {kind: 'other', name: 'Other firmware'};
}
/* Where the board keeps its firmware, by its own table: the places differ from bar to bar. */
async function slots() {
  const t = await loader.readFlash(TABLE_AT, 0xC00), v = new DataView(t.buffer, t.byteOffset, t.byteLength), found = [];
  for (let i = 0; i + 32 <= t.length && v.getUint16(i, true) === 0x50aa; i += 32) if (t[i + 2] === 0) found.push(v.getUint32(i + 4, true));
  return found.length ? found : [APP_AT];
}
async function whatIsOn() {
  let found = null;
  for (const at of await slots()) {
    const f = firmwareIn(await loader.readFlash(at, 0x200));
    if (f && (!found || f.kind === 'stock')) found = f;   // stock in either slot is what would be lost
  }
  return found;
}

async function connect() {
  if (busy) return;
  busy = true;
  try { await connectNow(); } finally { busy = false; }
}
async function connectNow() {
  let port;
  try { port = await navigator.serial.requestPort({filters: USB}); }   // first, while the click still counts
  catch (e) {
    start(e && e.name === 'NotFoundError' ? 'No board was picked. Not in the list? Try another cable, or hold the board\u2019s BOOT button while you plug it in.' : 'The browser would not open the list of USB devices.');
    return;
  }
  await letGo;
  log = [];
  show({step: 2, leds: 'search', title: 'Looking at your board', sub: 'This takes a few seconds.', note: 'If nothing happens, hold the board\u2019s BOOT button, tap RESET, then let go of BOOT.'});
  moved();
  let what, size;
  try {
    const {ESPLoader, Transport} = await getTool();
    transport = new Transport(port, false);
    watch(port, transport);
    /* One speed throughout, the slow one: on a Panda Status P2's USB chip 460800 gave errors, and the library stays at a speed
       that answers at all. */
    loader = new ESPLoader({transport, baudrate: 115200, romBaudrate: 115200, terminal});
    await loader.main();
    const name = loader.chip.CHIP_NAME;
    if (!Object.hasOwn(CHIPS, name)) return failed('That is another chip', `This board has an ${name}. Panda State runs on the ESP32 and the ESP32-C3.`);
    chip = name;
    const flash = await loader.detectFlashSize() || '';   // "4MB", "512KB"
    size = /MB$/.test(flash) ? parseInt(flash, 10) : 0;
    if (size < 4) return failed('Not enough room', 'This board has less than 4 MB of flash, which is what Panda State needs.');
    what = await whatIsOn();
  } catch (e) {
    if (e instanceof Trouble) return failed('Could not get ready', e.message);
    log.push(String(e && e.message || e));
    const shut = /open/i.test(String(e && e.message)) && /port/i.test(String(e && e.message));   // the browser does not say why
    return failed('Could not talk to the board', shut ? 'This computer would not open it. Another program may be using it.' : 'It did not answer.', [
      ...(shut && /Linux/.test(navigator.userAgent) ? ['On Linux your user may not be allowed to use USB boards. Run <code>sudo usermod -aG dialout $USER</code> (on Arch the group is <code>uucp</code>), sign out and in again, then try again.'] : []),
      'Close other programs that may be using the board, such as a serial monitor.',
      'Unplug it, hold its BOOT button, and plug it in again. Then let go.',
      'Try another USB cable. Some only charge.',
    ]);
  }
  const stock = what && what.kind === 'stock', panda = what && what.kind === 'panda';
  try { await findVersion(); } catch (e) { return failed('Could not get ready', e.message); }
  show({
    step: 2, leds: 'search', title: stock ? 'This is a Panda bar' : 'Found your board',
    sub: 'Everything on it will be erased.',
    body: `<div class="box good">${icon('ok', 'good')}<span class="sn"><b>${chip}</b><span>${size} MB of flash</span></span></div>`
      + '<div class="list">' + row('On it now', what ? what.name : 'Nothing') + row('To install', 'Panda State ' + version) + '</div>'
      + (stock ? `<div class="box warn">${icon('mind')}<span class="sn"><em>THINK FIRST</em><b>This erases the stock firmware for good</b><span>We can\u2019t give you a copy. <a href="${README}">Install from the bar\u2019s own page</a> instead, and it stays on the bar. Unplug it and plug it in again first: it is stopped while it is connected here.</span></span></div>`
        : panda ? `<div class="box warn">${icon('mind')}<span class="sn"><b>It already runs Panda State</b><span>To update it, use its own page: that keeps your settings. This clears them. Unplug it and plug it in again first: it is stopped while it is connected here.</span></span></div>` : ''),
    back: ['Not this one', () => { start('Unplug that board and plug it in again: it then starts as it did before.'); moved(); }],
    next: [stock ? 'Erase it anyway' : 'Erase and install', install, stock ? 'danger' : ''],
  });
  look = 'idle';
  moved();
}

async function install() {
  if (busy) return;
  busy = true;
  try { await installNow(); } finally { busy = false; }
}
async function installNow() {
  const percent = (share, words) => {
    filled = share;
    $('pct').textContent = Math.round(share * 100) + '%';
    if ($('now').textContent !== words) $('now').textContent = words;
  };
  show({
    step: 3, leds: 'search', title: 'Installing',
    body: '<div class="pct"><span id="now" role="status">Downloading Panda State</span><b id="pct"></b></div>',
    note: 'Leave the cable in and this tab open. It takes about two minutes.',
  });
  moved();
  try {
    const files = await getFiles();
    if (!await loader.isResponsive()) throw new Error('The board was unplugged, or restarted');
    writing = true;
    const whole = files.reduce((n, f) => n + f.data.length, 0), before = files.map((_, i) => files.slice(0, i).reduce((n, f) => n + f.data.length, 0));
    $('now').textContent = 'Erasing the board';
    await loader.writeFlash({
      fileArray: files, flashSize: 'keep', flashMode: 'keep', flashFreq: 'keep', eraseAll: true, compress: true, calculateMD5Hash: md5,
      reportProgress: (i, done, total) => {
        look = 'fill';
        const last = i === files.length - 1 && done >= total;
        percent((before[i] + files[i].data.length * done / total) / whole, last ? 'Checking what was written' : 'Writing Panda State');
      },
    });
    writing = false;
  } catch (e) {
    const begun = writing;
    writing = false;
    if (e instanceof Trouble) return failed('Nothing was changed', e.message);
    log.push(String(e && e.message || e));
    return failed(begun ? 'The install did not finish' : 'Nothing was changed', begun ? 'The board stopped answering part way. It is not broken: just start again.' : 'The board stopped answering before anything was erased.', [
      'Unplug the board and plug it in again, holding its BOOT button.',
      'Try another USB cable or another USB port.',
    ]);
  }
  await release();
  done();
}

function done() {
  show({
    step: 4, leds: 'done', colour: 'var(--good)', title: 'Panda State is on it',
    sub: 'Now tell it about your lights, your Wi-Fi and your printer.',
    body: '<div class="list">'
      + item(icon('1'), 'Unplug the board, then plug it in again', 'It starts in a few seconds')
      + item(icon('2'), 'Join its Wi-Fi', `Network <code>${AP.name}</code>, password <code>${AP.password}</code>`)
      + item(icon('3'), 'Open its page', `The set-up is at <a href="${AP.page}" target="_blank" rel="noopener">192.168.4.1</a>`)
      + item(icon('4'), ...chip === 'ESP32' ? ['Set up your strip', 'Its pin, its type and how many LEDs it has. On most ready-made controllers the data pin is <b>GPIO 16</b>. The board restarts: if your device drops off its Wi-Fi, join it again.'] : ['Choose the board', '<b>My own board</b>, then the pin your strip is on. For a wiped bar, choose the bar you have. The board restarts: if your device drops off its Wi-Fi, join it again (a Panda Status P2 is then called <code>PandaP2-Setup</code>).'])
      + '</div>',
    back: ['Install another', () => { start(); moved(); }],
    next: ['Open the set-up', () => window.open(AP.page, '_blank', 'noopener')],
  });
  moved();
}

start();
findVersion().catch(() => { /* said when it matters: on Connect */ });
