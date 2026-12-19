"""A virtual Panda State bar, for trying the page and linked bars without a second real one.

It serves the real page (firmware/src/page.h), answers the page's calls the way a bar does,
pretends to follow a printer that goes round ready, preparing, printing, finished and cooling,
and draws its strip from its own looks. It also takes part in linked bars exactly as a bar does
(GET /api/group, POST /api/group/join, /api/group/sync, POST /api/group, GET /api/bars), and
announces itself as _panda-state._tcp, so a real bar finds it under "Add a bar".

A real bar talks to other bars on port 80, so this needs port 80 (run it as root, or with the
right to bind low ports). Python 3.9 or later, nothing to install. avahi-publish and
avahi-browse (Linux) are used for the announcing and the finding; without them it still runs,
and is added by its address instead.

    sudo python3 vbar.py --page firmware/src/page.h --name VirtualBar

What it does not do: Wi-Fi, firmware, Home Assistant, add-ons or a real printer. Calls for those
are answered with ok and a note that it only pretends.
"""
import argparse, copy, http.server, json, math, os, random, shutil, socket, subprocess, threading, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--page', required=True, help='firmware/src/page.h')
ap.add_argument('--name', default='VirtualBar')
ap.add_argument('--id', default='panda_v1rt01', help='up to 13 characters')
ap.add_argument('--port', type=int, default=80)
ap.add_argument('--state-file', default=None, help='where its settings and group are kept between runs')
ap.add_argument('--no-announce', action='store_true')
ap.add_argument('--pretend-sound', action='store_true', help='in music mode, move the meter to a made-up sound level (for pictures)')
ap.add_argument('--board', default='p2', choices=['p2', 'status', 'lux', 'rgb', 'popstatus', 'aura', 'auramini'], help='which Panda board it pretends to be')
ap.add_argument('--pretend-bars', default=None, help='a JSON file of bars [{id,name,ip,version}] that a look on the network finds, read at each look (to try the menu of bars without avahi)')
ap.add_argument('--follow', default=None, help='the id of a linked bar to show as it is; set on its page too')
args = ap.parse_args()
VERSION = '1.1.0-virtual'
STATE_FILE = args.state_file or os.path.join(os.path.dirname(os.path.abspath(__file__)), 'vbar-%s.json' % args.id)
SHARED_KEYS = ['brightness', 'glow', 'mode', 'music', 'states', 'errorKinds', 'schedule', 'time', 'addon', 'cool']
STATES = ['idle', 'printing', 'paused', 'finished', 'cooling', 'ready', 'error', 'offline', 'preparing', 'off']
EFFECTS = ['solid', 'breathe', 'fill', 'flash', 'chase', 'rainbow', 'gradient', 'waves', 'scroll', 'theatre', 'scanner', 'meteor',
           'fire', 'twinkle', 'sparkle', 'rain', 'aurora', 'heartbeat', 'strobe', 'candle', 'ripple', 'stack', 'fade', 'plasma',
           'lava', 'juggle', 'bounce', 'dissolve', 'fireworks', 'lightning', 'highlight', 'drip']
LEDS = 25
started = time.time()
lock = threading.RLock()


def my_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(('192.0.2.1', 9))
        return s.getsockname()[0]
    except OSError:
        return '127.0.0.1'
    finally:
        s.close()


def look(colour, colour2, effect, speed=50):
    return {'colour': colour, 'colour2': colour2, 'colour2Auto': False, 'effect': effect, 'speed': speed, 'level': 0, 'limit': 0, 'on': True}


def default_config():
    return {
        'schedule': {'enabled': False, 'from': '22:00', 'to': '07:00', 'level': 0},
        'time': {'tz': 'UTC0', 'zone': 'UTC'},
        'addon': {'show': '', 'when': 'always', 'rotate': [], 'every': 10},
        'brightness': 80, 'order': 'GRB', 'reversed': False, 'glow': True, 'controllers': True,
        'doorEndsFinish': True, 'pauseError': False, 'followPrinter': True, 'cool': {'minutes': 10, 'target': 35},
        'mode': 'status', 'music': {'sensitivity': 'medium'},
        'states': {
            'idle': look('#4060FF', '#000000', 'breathe'), 'printing': look('#FFFFFF', '#202020', 'fill'),
            'paused': look('#FFB000', '#000000', 'breathe'), 'finished': look('#00FF40', '#000000', 'solid'),
            'cooling': look('#00A0FF', '#000000', 'fill'), 'ready': look('#00FF40', '#004010', 'gradient'),
            'error': look('#FF0000', '#000000', 'flash'), 'offline': look('#600060', '#000000', 'breathe'),
            'preparing': look('#FF8000', '#000000', 'chase'),
        },
        'errorKinds': {'plate': {'colour': '#FF4FD8', 'effect': 'ripple', 'on': True},
                       'filament': {'colour': '#FF8A3D', 'effect': 'chase', 'on': True},
                       'printer': {'colour': '#FF0000', 'effect': 'strobe', 'on': True}},
    }


# ---------------------------------------------------------------- what it keeps
wifi_try = {}
upd = {'auto': True, 'self': False, 'from': '02:00', 'to': '05:00'}   # the update settings; not kept between runs
BOARD_NAMES = {'p2': 'Panda Status P2', 'status': 'Panda Status', 'lux': 'Panda Lux RGB', 'rgb': 'Panda RGB Controller', 'popstatus': 'PopStatus', 'aura': 'Panda Aura A1', 'auramini': 'Panda Aura A1 mini'}
bar = {'name': args.name, 'config': default_config(), 'rev': 0, 'members': [], 'follow': ''}
if os.path.exists(STATE_FILE):
    try:
        bar.update(json.load(open(STATE_FILE)))
    except (OSError, ValueError):
        pass
bar['config'].get('states', {}).pop('off', None)   # a real bar has no look of its own for off: it is dark
for m in bar['members']:
    m.update({'tellList': False, 'tellLook': False, 'fails': 0, 'retryAt': 0, 'seenAt': 0, 'why': ''})
if args.follow is not None:
    bar['follow'] = args.follow
logs = []
preview = {'state': None, 'kind': None, 'until': 0}
group = {'job': None, 'arg': '', 'msg': '', 'dirtyAt': None, 'body': '', 'pulled': None, 'pulledAt': 0}
scan = {'done': False, 'busy': False, 'bars': []}
known = []   # the bars this one has found, as the firmware's knownBars: {id, name, ip, here}


def log(text, *a):
    line = '%d:%02d:%02d %s' % (int(time.time() - started) // 3600, int(time.time() - started) // 60 % 60, int(time.time() - started) % 60, text % a if a else text)
    with lock:
        logs.append(line)
        del logs[:-200]
    print(line, flush=True)


def save():
    with lock:
        keep = {'name': bar['name'], 'config': bar['config'], 'rev': bar['rev'], 'follow': bar.get('follow', ''),
                'members': [{k: m[k] for k in ('id', 'name', 'ip')} for m in bar['members']]}
    tmp = STATE_FILE + '.tmp'
    with open(tmp, 'w') as f:
        json.dump(keep, f)
    os.replace(tmp, STATE_FILE)


def merge(into, change):
    for k, v in change.items():
        if isinstance(v, dict) and isinstance(into.get(k), dict):
            merge(into[k], v)
        else:
            into[k] = copy.deepcopy(v)


def apply_config(change):
    """The bar's own checks, the ones that matter for trying it: anything else is taken."""
    if 'states' in change:
        for name, one in change['states'].items():
            if name not in STATES or name == 'off':
                return 'Unknown state ' + name
            if isinstance(one, dict) and 'effect' in one and one['effect'] not in EFFECTS:
                return 'Unknown effect ' + str(one['effect'])
    if 'brightness' in change and not (isinstance(change['brightness'], int) and 0 <= change['brightness'] <= 100):
        return 'Brightness is 0-100'
    if 'mode' in change and change['mode'] not in ('status', 'music'):
        return 'Mode is status or music'
    merge(bar['config'], change)
    return None


def next_rev(at_least=0):
    now = int(time.time())
    return max(now if now > 1700000000 else 0, max(bar['rev'], at_least) + 1)


def shared():
    return {k: copy.deepcopy(bar['config'][k]) for k in SHARED_KEYS if k in bar['config']}


def group_changed(change):
    if not bar['members'] or not any(k in change for k in SHARED_KEYS):
        return
    bar['rev'] = next_rev()
    group['dirtyAt'] = time.time()


def group_apply(shared_cfg, rev, frm):
    with lock:
        if rev <= bar['rev']:
            return False
        before = copy.deepcopy(bar['config'])
        err = apply_config(shared_cfg)
        if err:
            bar['config'] = before
            log('Group: settings from %s refused: %s', frm, err)
            return False
        bar['rev'] = rev
    save()
    log('Group: settings from %s', frm)
    return True


# ---------------------------------------------------------------- the pretend printer
CYCLE = [('ready', 25), ('preparing', 12), ('printing', 90), ('finished', 15), ('cooling', 18)]


def printer_now():
    t = (time.time() - started) % sum(d for _, d in CYCLE)
    for name, d in CYCLE:
        if t < d:
            pct = int(100 * t / d) if name == 'printing' else (100 if name in ('finished', 'cooling') else 0)
            bed = {'ready': 24, 'preparing': 24 + int(41 * t / d), 'printing': 65, 'finished': 63, 'cooling': 63 - int(28 * t / d)}[name]
            return name, pct, bed, t / d
        t -= d
    return 'ready', 0, 24, 0


# The state a switched-off one gives way to, as the bar's ST_INSTEAD.
INSTEAD = {'idle': 'off', 'printing': 'idle', 'paused': 'printing', 'finished': 'ready', 'cooling': 'finished',
           'ready': 'idle', 'error': 'idle', 'offline': 'off', 'preparing': 'printing'}
AUTO = None   # a second colour worked out from the first


def switched_on(name, states):
    for _ in range(len(STATES)):
        if name == 'off' or states.get(name, {}).get('on', True):
            break
        name = INSTEAD[name]
    return name if name == 'off' or states.get(name, {}).get('on', True) else 'off'


def hexint(c):
    try:
        return int((c or '#000000').lstrip('#')[:6], 16)
    except ValueError:
        return 0


def shown():
    """What the strip shows now, as the bar's shown(): the state, where it came from, the printer's percent and bed, the look, the fill (0-100) and the kind of error."""
    name, pct, bed, frac = printer_now()
    source, kind, fill = 'printer', None, (1 - frac) * 100 if name == 'cooling' else pct
    cfg = bar['config']
    if preview['state'] and time.time() < preview['until']:
        name, source, kind, fill = preview['state'], 'preview', preview['kind'], preview.get('progress', 60)
    else:
        name = switched_on(name, cfg['states'])
    one = cfg['states'].get(name, {})
    lk = {'colour': hexint(one.get('colour')), 'colour2': AUTO if one.get('colour2Auto') else hexint(one.get('colour2')),
          'effect': one.get('effect', 'solid'), 'speed': one.get('speed', 50), 'level': one.get('level', 0)}
    k = cfg.get('errorKinds', {}).get(kind or '', {})
    if name == 'error' and kind and (source == 'preview' or k.get('on')):
        lk.update({'colour': hexint(k.get('colour')), 'effect': k.get('effect', lk['effect']), 'colour2': AUTO})
    return name, source, pct, bed, lk, fill, kind


# ---------------------------------------------------------------- the bar's own drawing
# A line-for-line copy of render() and paintEffect() in firmware/src/main.cpp, so a look shows here as it does on a bar.
# Keep it in step when those change.
def partner_of(colour):
    r, g, b = ((colour >> 16) & 255) / 255, ((colour >> 8) & 255) / 255, (colour & 255) / 255
    hi, lo = max(r, g, b), min(r, g, b)
    span = hi - lo
    if span < 0.08:
        return 0x4060FF
    h = math.fmod((g - b) / span, 6) if hi == r else (b - r) / span + 2 if hi == g else (r - g) / span + 4
    h = math.fmod(h / 6 + 1 + 1 / 6, 1) * 6
    s_, v = span / hi, hi
    f = h - int(h)
    p, q, u = v * (1 - s_), v * (1 - s_ * f), v * (1 - s_ * (1 - f))
    rr, gg, bb = [(v, u, p), (q, v, p), (p, v, u), (p, q, v), (u, p, v), (v, p, q)][int(h) % 6]
    return (int(rr * 255) << 16) | (int(gg * 255) << 8) | int(bb * 255)


def hsv(h):
    x = h * 6
    sector, f = int(x) % 6, x - int(x)
    q = 1 - f
    rr, gg, bb = [(1, f, 0), (q, 1, 0), (0, 1, f), (0, q, 1), (f, 0, 1), (1, 0, q)][sector]
    return int(rr * 255), int(gg * 255), int(bb * 255)


def cmix(a, b, k):
    return [a[c] + (b[c] - a[c]) * k for c in range(3)]


def along(pal, x):
    f = math.fmod(math.fmod(x, 1) + 1, 1) * 2
    i = int(f)
    return cmix(pal[i % 2], pal[(i + 1) % 2], f - i)


def clamp(x, lo, hi):
    return lo if x < lo else hi if x > hi else x


LAMP = EFFECTS.index('gradient')   # this one and every effect after it are drawn by paint_effect


class Painter:
    def __init__(self):
        n = LEDS
        self.heat, self.glow, self.flick, self.dis = [0.0] * n, [0.0] * n, [0.0] * n, [0.0] * n
        self.tint = [[0.0, 0.0, 0.0] for _ in range(n)]
        self.dis_to = [False] * n
        self.drops, self.flick_all, self.bolt, self.bolt_from, self.bolt_to = [], 1.0, 0.0, 0, 0
        self.fxc = [[0.0, 0.0, 0.0] for _ in range(n)]
        self.fxl = [1.0] * n
        self.last = None
        self.frame = '0' * (n * 6)

    def paint_effect(self, effect, colour, colour2, speed, t, dt):
        rnd = random.random
        pal = [[(colour >> 16) & 255, (colour >> 8) & 255, colour & 255], [(colour2 >> 16) & 255, (colour2 >> 8) & 255, colour2 & 255]]
        WHITE = [255, 255, 255]
        s = 0.5 + speed / 100 * 7.5
        N = LEDS
        TAU = 2 * math.pi
        cyc = lambda x, period: math.fmod(x, period)
        wave_drift, wave_bend, wave_level = cyc(t * 0.05 * s, 1), cyc(t * 0.6 * s, TAU), cyc(t * 0.9 * s, TAU)
        scroll, scanner, meteor = cyc(t * 0.07 * s, 1), cyc(t * s * 1.5, TAU), cyc(t * s * 2.6, N + 14)
        theatre = int(cyc(t * s * 3, 3))
        aurora1, aurora2, aurora_drift = cyc(t * s * 0.35, TAU), cyc(t * s * 0.25, TAU), cyc(t * 0.02 * s, 1)
        heart, strobe, ripple, stack = cyc(t * s * 0.25, 1), cyc(t * s * 0.6, 1), cyc(t * s * 1.6, TAU), cyc(t * s * 0.12, 2)
        fade, plasma1, plasma2, plasma_drift = cyc(t * s * 0.4, TAU), cyc(t * s * 0.9, TAU), cyc(t * s * 0.6, TAU), cyc(t * 0.03 * s, 1)
        lava1, lava2, drip = cyc(t * s * 0.15, TAU), cyc(t * s * 0.11, TAU), cyc(t * s * 0.2, 1)
        juggle = [(N - 1) * (0.5 + 0.5 * math.sin(cyc(t * s * (0.55 + 0.21 * n) + n * 2.1, TAU))) for n in range(3)]
        bounce = [(N - 1) * abs(math.sin(cyc(t * s * (0.45 + 0.13 * n) + n * 0.9, TAU / 2))) for n in range(3)]
        fxc, fxl = self.fxc, self.fxl
        for i in range(N):
            c, k = fxc[i], 1.0
            if effect == 'gradient':
                c = cmix(pal[0], pal[1], i / (N - 1))
            elif effect == 'waves':
                c = along(pal, i / N + wave_drift + 0.12 * math.sin(wave_bend + i / 3))
                k = 0.55 + 0.45 * math.sin(i / 2.5 - wave_level)
            elif effect == 'scroll':
                c = along(pal, i / N + scroll)
            elif effect == 'theatre':
                on = (i + theatre) % 3 == 0
                c, k = list(pal[0] if on else pal[1]), 1 if on else 0.25
            elif effect == 'scanner':
                pos = (N - 1) * (0.5 - 0.5 * math.cos(scanner))
                m = clamp(1 - abs(i - pos) / 3, 0, 1)
                c, k = cmix(pal[1], pal[0], m), 0.25 + 0.75 * m
            elif effect == 'meteor':
                behind = meteor - i
                glow_at = math.exp(-(behind * behind) / 2.2) if behind < 0 else math.exp(-behind / 4.5)
                c, k = along(pal, 1 - i / N * 0.6), math.sqrt(clamp(glow_at, 0, 1))
            elif effect == 'aurora':
                v = clamp(0.5 + 0.5 * math.sin(i * 0.35 + aurora1) * math.sin(i * 0.17 - aurora2 + 1.7) + 0.15, 0, 1)
                c, k = along(pal, 0.5 * v + i / N * 0.3 + aurora_drift), 0.5 + 0.5 * v
            elif effect == 'heartbeat':
                beat = lambda x, at: math.exp(-((x - at) / 0.045) ** 2)
                b = max(beat(heart, 0.08), 0.7 * beat(heart, 0.28))
                c, k = cmix(pal[1], pal[0], b), math.sqrt(0.04 + 0.96 * b)
            elif effect == 'strobe':
                on = strobe < 0.12
                c, k = list(pal[0] if on else pal[1]), 1 if on else 0
            elif effect == 'ripple':
                w = 0.5 + 0.5 * math.sin(abs(i - (N - 1) / 2) * 0.9 - ripple)
                c, k = cmix(pal[1], pal[0], w), 0.3 + 0.7 * w
            elif effect == 'stack':
                edge = stack * N if stack < 1 else (2 - stack) * N
                on = clamp(edge - i, 0, 1)
                c, k = cmix(pal[1], pal[0], on), 0.35 + 0.65 * on
            elif effect == 'fade':
                c = cmix(pal[0], pal[1], 0.5 - 0.5 * math.cos(fade))
            elif effect == 'plasma':
                x = 0.5 + 0.25 * (math.sin(i * 0.4 + plasma1) + math.sin(i * 0.23 - plasma2))
                c, k = along(pal, 0.5 * x + plasma_drift), 0.55 + 0.45 * x
            elif effect == 'lava':
                raw = 0.5 + 0.5 * math.sin(i * 0.31 + lava1) * math.cos(i * 0.13 - lava2)
                m = clamp((raw - 0.35) / 0.3, 0, 1)
                sm = m * m * (3 - 2 * m)
                c, k = cmix(pal[1], pal[0], sm), 0.45 + 0.55 * sm
            elif effect in ('juggle', 'bounce'):
                k = 0
                for n, at in enumerate(juggle if effect == 'juggle' else bounce):
                    d = (i - at) / (1.3 if effect == 'juggle' else 0.8)
                    g = math.exp(-d * d)
                    if g > k:
                        k, c = g, along(pal, n / 3)
                k = math.sqrt(k)
            elif effect == 'drip':
                c, k = list(pal[0]), 0
                if drip < 0.5:
                    if i == N - 1:
                        k = math.sqrt(drip * 2)
                else:
                    f = (drip - 0.5) * 2
                    pos = (N - 1) * (1 - f * f)
                    behind = i - pos
                    k = 0 if behind < -0.5 else 1 if behind < 0.5 else 1 - behind / 3 if behind < 3 else 0
                    if f > 0.9 and i < 3:
                        k = max(k, (1 - (f - 0.9) * 10) * (1 - i / 3))
                        c = cmix(pal[0], pal[1], 0.5)
                k = math.sqrt(clamp(k, 0, 1))
            fxc[i], fxl[i] = c, k

        if effect == 'fire':
            for _ in range(max(1, round(dt * 30 * max(0.5, s / 4)))):
                for i in range(N):
                    self.heat[i] = max(0, self.heat[i] - rnd() * ((55 * 10 / N + 2) / 255))
                for i in range(N - 1, 1, -1):
                    self.heat[i] = (self.heat[i - 1] + self.heat[i - 2] + self.heat[i - 2]) / 3
                if rnd() < 0.65:
                    at = int(rnd() * 4)
                    self.heat[at] = min(1, self.heat[at] + 0.6 + rnd() * 0.4)
            for i in range(N):
                x = clamp(self.heat[i], 0, 1) * 3
                fxc[i] = [x * 255 if x < 1 else 255, 0 if x < 1 else (x - 1) * 255 if x < 2 else 255, 0 if x < 2 else (x - 2) * 255]
                fxl[i] = 1
        elif effect == 'candle':
            self.flick_all = clamp(self.flick_all + (rnd() - 0.5) * dt * s * 2.2, 0.55, 1)
            self.flick_all += (0.85 - self.flick_all) * min(1, dt * 1.5)
            for i in range(N):
                if self.flick[i] <= 0:
                    self.flick[i] = 0.8
                self.flick[i] = clamp(self.flick[i] + (rnd() - 0.5) * dt * s * 1.6, 0.5, 1)
                v = clamp(self.flick_all * self.flick[i], 0, 1)
                fxc[i], fxl[i] = cmix(pal[1], pal[0], v), v
        elif effect == 'twinkle':
            for i in range(N):
                self.glow[i] = max(0, self.glow[i] - dt * 0.9 * s / 4)
                if rnd() < dt * s * 0.5:
                    self.glow[i], self.tint[i] = 1, along(pal, rnd())
                fxc[i], fxl[i] = list(self.tint[i]), self.glow[i]
        elif effect == 'sparkle':
            for i in range(N):
                self.glow[i] = max(0, self.glow[i] - dt * 6)
                if rnd() < dt * s * 0.8:
                    self.glow[i] = 1
                fxc[i], fxl[i] = cmix(pal[0], WHITE, self.glow[i]), 0.55 + 0.45 * self.glow[i]
        elif effect == 'dissolve':
            for i in range(N):
                if rnd() < dt * s * 0.25:
                    self.dis_to[i] = not self.dis_to[i]
                self.dis[i] += ((1 if self.dis_to[i] else 0) - self.dis[i]) * min(1, dt * 4)
                fxc[i], fxl[i] = cmix(pal[0], pal[1], self.dis[i]), 1
        elif effect == 'fireworks':
            if rnd() < dt * s * 0.6:
                at, col = int(rnd() * N), along(pal, rnd())
                for j in range(-2, 3):
                    i = at + j
                    if 0 <= i < N:
                        v = 1 if j == 0 else 0.6 if abs(j) == 1 else 0.25
                        if v >= self.glow[i]:
                            self.glow[i], self.tint[i] = v, list(col)
            for i in range(N):
                self.glow[i] = max(0, self.glow[i] - dt * 1.4)
                fxc[i] = cmix(self.tint[i], WHITE, (self.glow[i] - 0.85) * 4 if self.glow[i] > 0.85 else 0)
                fxl[i] = self.glow[i]
        elif effect == 'lightning':
            if self.bolt > 0:
                self.bolt = max(0, self.bolt - dt * 7)
            elif rnd() < dt * s * 0.25:
                self.bolt, self.bolt_from = 1, int(rnd() * N)
                self.bolt_to = min(N, self.bolt_from + 4 + int(rnd() * 14))
            elif rnd() < dt * 1.2 and self.bolt_to > self.bolt_from:
                self.bolt = 0.7
            if self.bolt == 0 and rnd() < dt * 1.5:
                self.bolt_to = self.bolt_from
            for i in range(N):
                lit = self.bolt > 0 and self.bolt_from <= i < self.bolt_to
                fxc[i] = cmix(pal[0], WHITE, 0.5) if lit else list(pal[1])
                fxl[i] = self.bolt if lit else 0.25
        elif effect == 'highlight':
            for i in range(N):
                if self.glow[i] <= 0 and rnd() < dt * s * 0.12:
                    self.glow[i] = 2
                if self.glow[i] > 0:
                    self.glow[i] = max(0, self.glow[i] - dt * 0.8)
                w = 2 - self.glow[i] if self.glow[i] > 1 else self.glow[i]
                fxc[i], fxl[i] = cmix(pal[0], pal[1], w), 0.7 + 0.3 * w
        elif effect == 'rain':
            self.drops = [d - dt * s * 5 for d in self.drops]
            self.drops = [d for d in self.drops if d >= -4]
            if len(self.drops) < 8 and rnd() < dt * s * 0.9:
                self.drops.append(N - 1)
            for i in range(N):
                fxc[i], fxl[i] = list(pal[0]), 0
            for d in self.drops:
                for j in range(4):
                    i = round(d + j)
                    if 0 <= i < N:
                        fxl[i] = max(fxl[i], 1 - j / 4)

    def render(self):
        name, source, pct, bed, lk, fill, kind = shown()
        cfg = bar['config']
        music = cfg.get('mode') == 'music' and source != 'preview'
        dark = name == 'off'
        fill_to = fill / 100 * LEDS
        now = time.monotonic()
        t = math.fmod(now - started_mono, 10000)
        dt = min(0.1, now - self.last) if self.last else 0.025
        self.last = now
        rate = 0.1 + lk['speed'] / 100 * 1.9
        sched = cfg.get('schedule', {})
        level = (sched.get('level', 0) if sched_active(sched) else lk['level'] or cfg.get('brightness', 100)) / 100
        colour, colour2 = lk['colour'], lk['colour2']
        base = ((colour >> 16) & 255, (colour >> 8) & 255, colour & 255)
        unlit = 0.2 if cfg.get('glow', True) else 0
        eff = lk['effect'] if lk['effect'] in EFFECTS else 'solid'
        lamp = not dark and EFFECTS.index(eff) >= LAMP
        if lamp:
            self.paint_effect(eff, colour, partner_of(colour) if colour2 is AUTO else colour2, lk['speed'], now - started_mono, dt)
        if music and args.pretend_sound:
            # a made-up beat: up at once, down slowly, as the bar's meter moves
            lv = 0.55 + 0.25 * math.sin(now * 2.1) * math.sin(now * 0.7) + 0.2 * max(0, math.sin(now * 7.9)) ** 3 - 0.08 * math.sin(now * 13.3)
            lv = clamp(lv, 0, 1)
            self.music_level = lv if lv > getattr(self, 'music_level', 0) else self.music_level * 0.88 + lv * 0.12
        elif not hasattr(self, 'music_level') or not music:
            self.music_level = 0
        heard[0] = self.music_level
        out = []
        for i in range(LEDS):
            r, g, b = base
            v = 1
            if music:
                # no microphone here: the meter stays at the bottom, as a bar's does in a silent room, unless --pretend-sound
                r, g, b = meter_colour(i / (LEDS - 1))
                lit = self.music_level * LEDS - i
                v = 1 if lit >= 1 else max(lit, 0)
            elif (eff if not dark else 'solid') == 'breathe':
                v = (0.10 if unlit else 0) + (0.90 if unlit else 1) * (0.5 - 0.5 * math.cos(2 * math.pi * t * rate * 0.5))
            elif not dark and eff == 'fill':
                lit = fill_to - i
                v = 1 if lit >= 1 else max(lit, unlit) if lit > 0 else unlit
                if colour2 is not AUTO:
                    k = clamp(lit, 0, 1)
                    under = (1 - k) * 0.1225
                    r = base[0] * k + ((colour2 >> 16) & 255) * under
                    g = base[1] * k + ((colour2 >> 8) & 255) * under
                    b = base[2] * k + (colour2 & 255) * under
                    v = 1
            elif not dark and eff == 'flash':
                v = 1 if math.fmod(t * rate * 2, 1) < 0.5 else (0.15 if unlit else 0)
            elif not dark and eff == 'chase':
                head = math.fmod(t * rate * LEDS * 0.5, LEDS)
                behind = math.fmod(head - i + LEDS, LEDS)
                v = max(1 - behind / 6 if behind < 6 else unlit, unlit)
            elif not dark and eff == 'rainbow':
                r, g, b = hsv(math.fmod(i / LEDS + t * rate * 0.2, 1))
            elif lamp:
                r, g, b = (clamp(x, 0, 255) for x in self.fxc[i])
                v = self.fxl[i]
            if dark and not music:
                v = 0
            scale = v * v * level
            out.append('%02x%02x%02x' % tuple(int(int(x) * scale) for x in (r, g, b)))
        self.frame = ''.join(out)


heard = [0.0]   # the made-up sound level (--pretend-sound), 0 to 1, for the status's microphone line


def meter_colour(at):
    """The music meter's colour along the bar, as the bar's meterColour(): blue, green, yellow, orange, red."""
    stops = ((0, 0, 255), (0, 255, 0), (255, 255, 0), (255, 128, 0), (255, 0, 0))
    x = clamp(at, 0, 1) * 4
    i = 3 if x >= 4 else int(x)
    f = x - i
    return tuple(stops[i][k] + (stops[i + 1][k] - stops[i][k]) * f for k in range(3))


def sched_active(sched):
    """The schedule's dark spell, in the bar's time zone (the shared setting), as the bar's schedActive()."""
    if not sched.get('enabled') or sched.get('from') == sched.get('to'):
        return False
    try:
        tz = bar['config'].get('time', {}).get('tz')
        if tz and hasattr(time, 'tzset') and os.environ.get('TZ') != tz:
            os.environ['TZ'] = tz
            time.tzset()
        lt = time.localtime()
        now = lt.tm_hour * 60 + lt.tm_min
        a, b = [int(x.split(':')[0]) * 60 + int(x.split(':')[1]) for x in (sched['from'], sched['to'])]
    except (ValueError, KeyError, AttributeError, IndexError):
        return False
    return a <= now < b if a < b else now >= a or now < b


painter = Painter()
started_mono = time.monotonic()


def paint_task():
    while True:
        try:
            painter.render()
        except Exception as e:   # a bad look must not stop the strip for good
            log('Drawing failed: %s', e)
            time.sleep(1)
        time.sleep(0.025)


def frame():
    return followed['frame'] if following() and followed['frame'] else painter.frame


# ---------------------------------------------------------------- mirror, the sending side (as the firmware)
# A linked bar that asks ("PSM1S", its id in 14, this bar's id in 14, to UDP port 21330) is sent every frame
# ("PSM1F", this bar's id in 14, then R,G,B for each of the 25 LEDs) for five seconds after each ask. So a real bar
# can be set to mirror this one.
MIRROR_PORT = 21330


def mirror_task():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    s.bind(('', MIRROR_PORT))
    s.settimeout(0.025)
    wants, sent = {}, 0
    me = args.id.encode()[:13].ljust(14, b'\0')
    while True:
        try:
            data, addr = s.recvfrom(256)
        except socket.timeout:
            data = None
        except OSError:
            data = None
        if data and len(data) == 33 and data[:5] == b'PSM1S':
            who = data[5:19].split(b'\0')[0].decode(errors='replace')
            want = data[19:33].split(b'\0')[0].decode(errors='replace')
            with lock:
                linked = peer(who) is not None
            if want == args.id and linked:
                if addr not in wants:
                    log('Mirror: %s asked for this bar\'s lights', who)
                wants[addr] = time.time() + 5
        now = time.time()
        for a in [a for a, until in wants.items() if until < now]:
            del wants[a]
        if wants and now - sent >= 0.025:
            sent = now
            try:
                pkt = b'PSM1F' + me + bytes.fromhex(frame())[:75].ljust(75, b'\0')
                for a in wants:
                    s.sendto(pkt, a)
            except (OSError, ValueError):
                pass


# ---------------------------------------------------------------- following a linked bar
# With "follow" set to a linked bar's id, this one shows what that bar shows: its strip, its state and its add-on, read from
# it about four times a second, in place of its own pretend printer. Its own settings and the group go on as before.
followed = {'frame': None, 'status': None, 'at': 0, 'ok': False}


def follow_target():
    with lock:
        m = peer(bar.get('follow') or '')
        return dict(m) if m else None


def follow_task():
    last_status = 0
    while True:
        m = follow_target()
        if not m:
            followed.update({'frame': None, 'status': None, 'ok': False})
            time.sleep(0.5)
            continue
        try:
            with urllib.request.urlopen('http://%s/api/frame' % m['ip'], timeout=1.5) as r:
                hexs = r.read().decode()
            if len(hexs) == LEDS * 6:
                followed.update({'frame': hexs, 'at': time.time()})
            if time.time() - last_status > 2:
                last_status = time.time()
                code, st = http_json(m['ip'], '/api/status', timeout=3)
                if code == 200 and isinstance(st, dict):
                    followed['status'] = st
        except (OSError, ValueError):
            pass
        followed['ok'] = time.time() - followed['at'] < 5
        time.sleep(0.25)


def following():
    """The status of the bar being followed, while it answers; None otherwise."""
    return followed['status'] if bar.get('follow') and followed['ok'] and followed['status'] else None


# ---------------------------------------------------------------- status
def status():
    name, source, pct, bed, lk, fill, kind = shown()
    pstate = printer_now()[0]
    with lock:
        members = [{'id': m['id'], 'name': m['name'], 'ip': m['ip'], 'inStep': not m['tellLook'] and not m['tellList'] and not m['fails'],
                    **({'seen': int(time.time() - m['seenAt'])} if m['seenAt'] else {}), **({'why': m['why']} if m['fails'] else {})}
                   for m in bar['members']]
        cfg = copy.deepcopy(bar['config'])
    return {
        'firmware': 'panda', 'version': VERSION, 'build': VERSION + ' (virtual bar)', 'uptime': int(time.time() - started),
        'resetReason': 'power on', 'nvs': {'used': 100, 'free': 278, 'total': 378, 'lastSaveOk': True},
        'heap': 90000, 'heapBlock': 70000, 'ip': my_ip(), 'hostname': bar['name'], 'hostnameDefault': 'pandastate',
        'rssi': -55, 'setupNetwork': False, 'wifiName': 'Virtual network', 'wifiConnected': True,
        'ap': {'up': False, 'always': False, 'ssid': 'PandaP2-Setup', 'ip': '192.168.4.1', 'clients': 0, 'defaultPassword': 'pandastate'},
        **({'wifiTry': dict(wifi_try, ago=int(time.time() - wifi_try['at']))} if wifi_try else {}),
        'onTrial': False, 'leds': LEDS, 'board': args.board, 'boardName': BOARD_NAMES[args.board], 'boardHow': 'owner',
        'state': name, 'source': source, 'lightOff': False, 'id': args.id, 'barsKnown': len(known),
        'group': {'rev': bar['rev'], 'busy': group['job'] is not None, 'message': group['msg'], 'members': members},
        'said': name, 'progress': pct, 'previewing': source == 'preview', 'linkAge': 1, 'mode': cfg.get('mode', 'status'),
        'clock': {'known': True, 'now': time.strftime('%H:%M'), 'dark': False},
        'addons': [], 'addonShowing': None,
        'addonFile': {'from': '', 'url': '', 'id': '', 'name': '', 'author': '', 'description': '', 'kind': 'none', 'loading': False, 'error': ''},
        'library': [], 'librarySlots': 6,
        'update': {'phase': 'current', 'latest': 'v1.1.0', 'percent': 0, 'message': '', 'page': '', 'auto': upd['auto'],
                   'self': upd['self'], 'from': upd['from'], 'to': upd['to'],
                   'repo': 'ImSammyTTV/Panda-State', 'checkedAgo': 60},
        'homeAssistant': {'on': False, 'host': '', 'port': 1883, 'user': '', 'hasPassword': False, 'prefix': 'homeassistant',
                          'connected': False, 'error': '', 'topic': 'panda/' + args.id, 'manual': False},
        'mic': {'found': True, 'running': True, 'blocked': False, 'db': round(-50.0 + 30 * heard[0], 1), 'level': round(heard[0], 2)}, 'buttonDown': False,
        'printer': {'paired': True, 'type': 'bambu', 'ip': '192.0.2.10', 'serial': 'VIRTUAL0000000', 'model': 'Virtual printer',
                    'port': 8883, 'hasKey': False, 'connected': True, 'error': '', 'errorKind': kind or '', 'gcode': '',
                    'percent': pct, 'bed': bed, 'state': pstate,
                    'filament': {'colour': '#F7F3F0', 'type': 'PLA', 'loaded': True},
                    'trays': [{'tray': 0, 'colour': '#F330F9', 'type': 'PLA'}, {'tray': 1, 'colour': '#30C0F9', 'type': 'PETG'}]},
        'slot': 'app0', 'otherSlot': {'label': 'app1', 'project': 'arduino-lib-builder', 'version': '', 'built': '', 'board': 'all',
                                      'panda': VERSION, 'ours': True},
        'frame': frame(), 'effects': EFFECTS, 'config': cfg,
    } | followed_part()


def followed_part():
    """What is taken from the bar being followed: what it shows and why. Its printer's serial and file are left out."""
    st = following()
    if not st:
        return {}
    pr = dict(st.get('printer') or {})
    pr.update({'serial': '', 'gcode': ''})
    keep = {k: st[k] for k in ('state', 'source', 'said', 'progress', 'previewing', 'lightOff', 'addonShowing', 'addons', 'addonFile',
                               'library', 'librarySlots', 'mode', 'clock', 'mic') if k in st}
    return dict(keep, printer=pr, frame=frame())


# ---------------------------------------------------------------- talking to other bars
def http_json(ip, path, body=None, timeout=5):
    data = json.dumps(body).encode() if body is not None else None
    req = urllib.request.Request('http://%s%s' % (ip, path), data=data, method='POST' if data else 'GET',
                                 headers={'Content-Type': 'application/json'} if data else {})
    try:
        with urllib.request.urlopen(req, timeout=timeout) as r:
            return r.status, json.loads(r.read() or b'{}')
    except urllib.error.HTTPError as e:
        return e.code, None
    except (OSError, ValueError):
        return -1, None


def members_list(leaving=None):
    out = [{'id': args.id, 'name': bar['name'], 'ip': my_ip()}]
    out += [{'id': m['id'], 'name': m['name'], 'ip': m['ip']} for m in bar['members'] if m['id'] != leaving]
    return out


def peer(mid):
    return next((m for m in bar['members'] if m['id'] == mid), None)


def new_member(mid, name, ip):
    return {'id': mid, 'name': name, 'ip': ip, 'tellList': False, 'tellLook': False, 'fails': 0, 'retryAt': 0, 'seenAt': time.time(), 'why': ''}


def find_bars():
    if args.pretend_bars:
        try:
            with open(args.pretend_bars) as f:
                return [b for b in json.load(f) if b.get('id') != args.id]
        except (OSError, ValueError):
            return []
    if not shutil.which('avahi-browse'):
        return []
    try:
        out = subprocess.run(['avahi-browse', '-rtp', '_panda-state._tcp'], capture_output=True, text=True, timeout=10).stdout
    except (OSError, subprocess.TimeoutExpired):
        return []
    found = {}
    for line in out.splitlines():
        f = line.split(';')
        if len(f) < 10 or f[0] != '=' or f[2] != 'IPv4':
            continue
        txt = dict(p.strip('"').split('=', 1) for p in f[9].split('" "') if '=' in p)
        if txt.get('id') and txt['id'] != args.id:
            found[txt['id']] = {'id': txt['id'], 'name': txt.get('name') or f[3], 'ip': f[7], 'version': txt.get('ver', '')}
    with lock:
        for b in found.values():
            m = peer(b['id'])
            if m:
                m['ip'] = b['ip']
    return list(found.values())


def why(code):
    return 'Not answering' if code < 0 else 'Needs Panda State 1.0' if code == 404 else 'Answered %d' % code


def do_add(host):
    code, them = http_json(host, '/api/group')
    if code == 404:
        group['msg'] = 'The bar at %s needs Panda State 1.0 first' % host
        return
    if code != 200 or not isinstance(them, dict):
        group['msg'] = 'No Panda State bar answered at %s' % host
        return
    mid = them.get('id', '')
    with lock:
        if mid == args.id:
            group['msg'] = 'That is this bar'
            return
        if peer(mid):
            group['msg'] = '%s is already in the group' % them.get('name', mid)
            return
        if any(not peer(m.get('id', '')) for m in them.get('members', [])):
            group['msg'] = '%s is linked with other bars: unlink it on its own page first' % them.get('name', mid)
            return
        m = new_member(mid, them.get('name', ''), host)
        bar['members'].append(m)
        for x in bar['members']:
            x['tellList'] = True
        bar['rev'] = next_rev(them.get('rev', 0))
        group['dirtyAt'] = time.time() - 2
    save()
    group['msg'] = 'Linked with %s. It takes this bar\'s looks now.' % m['name']
    log('Group: added %s (%s)', m['name'], m['ip'])


def do_remove(arg, leave):
    with lock:
        everyone = [dict(m) for m in bar['members']]
    if leave:
        body = {'from': args.id, 'members': members_list(leaving=args.id)}
        for m in everyone:
            http_json(m['ip'], '/api/group/join', body)
        with lock:
            bar['members'] = []
        save()
        group['msg'] = 'This bar is no longer linked'
        log('Group: left')
        return
    with lock:
        gone = peer(arg)
        if not gone:
            group['msg'] = ''
            return
        bar['members'].remove(gone)
        for m in bar['members']:
            m['tellList'] = True
    save()
    http_json(gone['ip'], '/api/group/join', {'from': args.id, 'members': []})
    group['msg'] = '%s is no longer linked' % gone['name']
    log('Group: removed %s', gone['name'])


def know(found):
    # As knownBars: a find updates the list, and one it missed is asked at its last address before it shows as gone.
    with lock:
        for k in known:
            k['here'] = False
        for b in found:
            k = next((k for k in known if k['id'] == b['id']), None)
            if not k:
                if len(known) >= 12:
                    continue
                k = {'id': b['id']}
                known.append(k)
            k.update(name=b['name'], ip=b['ip'], here=True)
        missed = [dict(k) for k in known if not k['here']]
    for k in missed:
        code, them = http_json(k['ip'], '/api/group', timeout=3)
        if code == 200 and them and them.get('id') == k['id']:
            with lock:
                for x in known:
                    if x['id'] == k['id']:
                        x['here'] = True


def group_task():
    first = time.time() + 3
    while True:
        time.sleep(0.3)
        if first and time.time() > first:
            first = None
            if not scan['busy']:
                scan['wanted'] = True
        if scan.get('wanted'):
            scan['wanted'] = False
            scan['busy'] = True
            scan['bars'] = find_bars()
            know(scan['bars'])
            scan['busy'], scan['done'] = False, True
        job = group['job']
        if job:
            if job == 'add':
                do_add(group['arg'])
            else:
                do_remove(group['arg'], job == 'leave')
            group['job'] = None
        with lock:
            if group['dirtyAt'] and time.time() - group['dirtyAt'] > 1.5:
                group['dirtyAt'] = None
                group['body'] = {'from': args.id, 'rev': bar['rev'], 'shared': shared()}
                for m in bar['members']:
                    m['tellLook'], m['retryAt'] = True, 0
            owed = [dict(m) for m in bar['members'] if (m['tellList'] or m['tellLook']) and time.time() >= m['retryAt']]
        for m in owed:
            lst = m['tellList']
            body = {'from': args.id, 'members': members_list()} if lst else group['body']
            code, _ = http_json(m['ip'], '/api/group/join' if lst else '/api/group/sync', body)
            with lock:
                p = peer(m['id'])
                if not p:
                    continue
                if code == 200:
                    p['tellList' if lst else 'tellLook'] = False
                    p.update({'fails': 0, 'why': '', 'seenAt': time.time()})
                else:
                    p['fails'] = min(250, p['fails'] + 1)
                    p['why'] = why(code)
                    p['retryAt'] = time.time() + min(30 * p['fails'], 300)
                lost = p['fails'] == 3
            if lost:
                find_bars()
        if bar['members'] and time.time() - group['pulledAt'] > 180:
            group['pulledAt'] = time.time()
            for m in [dict(x) for x in bar['members']]:
                code, them = http_json(m['ip'], '/api/group')
                with lock:
                    p = peer(m['id'])
                    if p and code == 200:
                        p['seenAt'] = time.time()
                        if not p['tellLook'] and not p['tellList']:
                            p['fails'], p['why'] = 0, ''
                    elif p and not p['fails']:
                        p.update({'fails': 1, 'why': why(code), 'retryAt': time.time() + 30})
                if code != 200 or not isinstance(them, dict) or them.get('id') != m['id']:
                    continue
                if not any(x.get('id') == args.id for x in them.get('members', [])):
                    with lock:
                        p = peer(m['id'])
                        if p and not p['tellList']:
                            bar['members'].remove(p)
                    save()
                    log('Group: %s no longer has this bar', m['name'])
                    continue
                if them.get('rev', 0) > bar['rev']:
                    group_apply(them.get('shared', {}), them['rev'], them.get('name', 'another bar'))


# ---------------------------------------------------------------- the web side
VPANEL = """<div id="vbar" style="position:fixed;left:16px;bottom:16px;z-index:80;display:flex;align-items:center;gap:10px;padding:8px 10px 8px 14px;border-radius:14px;background:var(--card);border:1px solid var(--line);box-shadow:0 12px 30px rgba(0,0,0,.35);font-size:13px">
<b style="font-weight:650">Virtual bar</b><span style="color:var(--t2)">shows</span>
<select id="vfollow" aria-label="What the virtual bar shows" style="width:auto;height:32px;padding:0 34px 0 10px;font-size:13px"></select><span id="vnote" style="color:var(--t2)"></span></div>
<style>@media(max-width:560px){#vbar{left:12px;right:12px;bottom:calc(84px + env(safe-area-inset-bottom))}}</style>
<script>(function(){const sel=document.getElementById('vfollow'),note=document.getElementById('vnote');let busy=0;
async function tick(){try{const v=await fetch('/api/virtual').then(r=>r.json());
  const opts='<option value="">its own pretend printer</option>'+v.members.map(m=>'<option value="'+m.id+'">'+m.name.replace(/[<&"]/g,'')+', as it is now</option>').join('');
  if(sel.dataset.o!==opts){sel.innerHTML=opts;sel.dataset.o=opts;}
  if(Date.now()-busy>3000)sel.value=v.follow||'';
  note.textContent=v.follow&&!v.ok?'(not answering: showing its own)':v.members.length?'':'(link a bar to follow it)';}catch(e){}}
sel.onchange=async()=>{busy=Date.now();await fetch('/api/virtual',{method:'POST',headers:{'Content-Type':'application/json'},body:JSON.stringify({follow:sel.value})});tick();};
tick();setInterval(tick,3000);})();</script>
"""


def page():
    s = open(args.page, encoding='utf-8').read()
    a = s.index('R"HTML(') + 7
    html = s[a:s.index(')HTML"', a)]
    return html.replace('</body>', VPANEL + '</body>', 1).encode('utf-8')


PRETEND = 'This is a virtual bar: it only pretends to do that'


class Handler(http.server.BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def log_message(self, *a):
        pass

    def send(self, code, ctype, body):
        self.send_response(code)
        self.send_header('Content-Type', ctype)
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def json(self, obj, code=200):
        self.send(code, 'application/json', json.dumps(obj).encode())

    def result(self, ok, message=''):
        self.json({'ok': ok, **({'message': message} if message else {})}, 200 if ok else 400)

    def body(self):
        n = int(self.headers.get('Content-Length') or 0)
        try:
            return json.loads(self.rfile.read(n) or b'{}')
        except ValueError:
            return None

    def do_GET(self):
        path, _, query = self.path.partition('?')
        if path == '/':
            return self.send(200, 'text/html; charset=utf-8', page())
        if path == '/api/status':
            return self.json(status())
        if path == '/api/virtual':
            with lock:
                members = [{'id': m['id'], 'name': m['name']} for m in bar['members']]
            return self.json({'follow': bar.get('follow', ''), 'ok': bool(following()), 'members': members})
        if path == '/api/frame':
            return self.send(200, 'text/plain', frame().encode())
        if path == '/api/log':
            with lock:
                text = 'Panda State %s, a virtual bar\n\n' % VERSION + '\n'.join(logs) + '\n'
            self.send_response(200)
            self.send_header('Content-Type', 'text/plain; charset=utf-8')
            self.send_header('Content-Disposition', 'attachment; filename="panda-state-report.txt"')
            self.send_header('Content-Length', str(len(text.encode())))
            self.end_headers()
            return self.wfile.write(text.encode())
        if path == '/api/group':
            with lock:
                return self.json({'id': args.id, 'name': bar['name'], 'version': VERSION, 'rev': bar['rev'],
                                  'members': [{'id': m['id'], 'name': m['name'], 'ip': m['ip']} for m in bar['members']],
                                  'shared': shared()})
        if path == '/api/bars':
            if 'again' in query or not scan['done']:
                if not scan['busy']:
                    scan['done'], scan['wanted'] = False, True
            if not scan['done']:
                return self.json({'scanning': True})
            with lock:
                return self.json({'bars': [dict(b, inGroup=peer(b['id']) is not None) for b in scan['bars']]})
        if path == '/api/bars/known':
            if 'again' in query and not scan['busy']:
                scan['done'], scan['wanted'] = False, True
            with lock:
                ids = {k['id'] for k in known}
                out = [dict(k) for k in known] + [{'id': m['id'], 'name': m['name'], 'ip': m['ip'], 'here': not m.get('fails')}
                                                  for m in bar['members'] if m['id'] not in ids]
            return self.json(dict({'known': out}, **({'scanning': True} if scan['busy'] or scan.get('wanted') else {})))
        if path == '/api/wifi/scan':
            return self.json({'networks': [{'ssid': 'Virtual network', 'rssi': -52, 'open': False},
                                           {'ssid': 'Next door', 'rssi': -78, 'open': False},
                                           {'ssid': 'Cafe guest', 'rssi': -84, 'open': True}],
                              'hidden': -70})
        self.send(404, 'text/plain', b'Not on a virtual bar')

    def do_POST(self):
        path = self.path.partition('?')[0]
        doc = self.body()
        if doc is None:
            return self.result(False, 'Body must be JSON')
        if path == '/api/bars/known':
            fid = doc.get('forget', '')
            with lock:
                if peer(fid):
                    return self.result(False, 'That bar is linked with this one: take it out of the group first')
                k = next((k for k in known if k['id'] == fid), None)
                if not k:
                    return self.result(False, 'This bar does not know that one')
                known.remove(k)
            return self.result(True, 'Forgotten')
        if path == '/api/config':
            with lock:
                before = copy.deepcopy(bar['config'])
                err = apply_config(doc)
                if err:
                    bar['config'] = before
                    log('  refused: %s', err)
                    return self.result(False, err)
                log('Settings changed: %s', ', '.join(doc.keys()))
                group_changed(doc)
            save()
            return self.result(True)
        if path == '/api/preview':
            if doc.get('state') not in STATES:
                return self.result(False, 'Unknown state')
            preview.update({'state': doc['state'], 'kind': doc.get('kind'), 'progress': doc.get('progress', 60), 'until': time.time() + (doc.get('seconds') or 8)})
            return self.result(True)
        if path == '/api/update':
            # Only the settings are kept: a virtual bar has nothing to look for or install.
            for k in ('auto', 'self'):
                if k in doc: upd[k] = bool(doc[k])
            for k in ('from', 'to'):
                if k in doc:
                    v = str(doc[k])
                    if len(v) != 5 or v[2] != ':' or not (v[:2] + v[3:]).isdigit() or int(v[:2]) > 23 or int(v[3:]) > 59:
                        return self.result(False, 'Times are HH:MM, 24-hour')
                    upd[k] = v
            return self.result(True)
        if path == '/api/wifi':
            # As the bar does on a working network: the new one is tried, and the virtual bar "goes back" after a few
            # seconds unless the name is one it can see.
            ssid = str(doc.get('ssid') or '')
            if not ssid or len(ssid) > 32:
                return self.result(False, 'Network name is 1-32 characters')
            ok = ssid == 'Virtual network'
            wifi_try.clear()
            wifi_try.update({'ssid': ssid, 'state': 'trying', 'at': time.time()})
            def settle():
                time.sleep(4)
                wifi_try.update({'state': 'joined' if ok else 'failed', 'at': time.time()})
                if not ok:
                    wifi_try['why'] = 'the bar could not find that network'
            threading.Thread(target=settle, daemon=True).start()
            return self.result(True, 'Trying "%s" now. If the bar gets on within 30 seconds it keeps it, and is then at http://%s.local on that network. If it can\'t, it goes back to "Virtual network" and says why here.' % (ssid, bar['name']))
        if path == '/api/hostname':
            name = (doc.get('hostname') or doc.get('name') or '').strip()
            if name:
                bar['name'] = name[:32]
                save()
            return self.result(True)
        if path == '/api/group/join':
            lst = doc.get('members', [])
            with lock:
                inside = any(m.get('id') == args.id for m in lst)
                bar['members'] = [new_member(m['id'], m.get('name', ''), m.get('ip', '')) for m in lst
                                  if inside and m.get('id') and m['id'] != args.id][:8]
                n = len(bar['members'])
            save()
            log('Group: now with %d other bar%s' % (n, '' if n == 1 else 's') if n else 'Group: unlinked')
            return self.json({'ok': True, 'id': args.id, 'name': bar['name']})
        if path == '/api/group/sync':
            with lock:
                p = peer(doc.get('from', ''))
                if p:
                    p['seenAt'] = time.time()
            if not p:
                return self.result(False, 'This bar is not in a group with that one')
            group_apply(doc.get('shared', {}), doc.get('rev', 0), p['name'] or doc.get('from'))
            return self.json({'ok': True, 'rev': bar['rev']})
        if path == '/api/group':
            if group['job']:
                return self.result(False, 'Still busy with the last one')
            if doc.get('add') is not None:
                host = str(doc['add']).strip().removeprefix('http://').rstrip('/')
                if not host:
                    return self.result(False, 'Give the bar\'s address, e.g. 192.168.1.50')
                group.update({'arg': host, 'msg': 'Asking %s\u2026' % host, 'job': 'add'})
            elif doc.get('remove') is not None:
                if not peer(doc['remove']):
                    return self.result(False, 'That bar is not in the group')
                group.update({'arg': doc['remove'], 'msg': 'Unlinking\u2026', 'job': 'remove'})
            elif doc.get('leave'):
                if not bar['members']:
                    return self.result(False, 'This bar is not linked with any other')
                group.update({'arg': '', 'msg': 'Leaving the group\u2026', 'job': 'leave'})
            else:
                return self.result(False, 'Send add, remove or leave')
            return self.result(True)
        if path == '/api/virtual':
            want = str(doc.get('follow') or '')
            if want and not peer(want):
                return self.result(False, 'Only a linked bar can be followed')
            bar['follow'] = want
            save()
            log('Following %s' % (peer(want)['name'] if want else 'nothing: its own pretend printer'))
            return self.result(True)
        return self.result(True, PRETEND)

    do_PUT = do_DELETE = do_POST


def announce():
    if args.no_announce or not shutil.which('avahi-publish'):
        log('Not announced on the network: add it by address (%s)', my_ip())
        return None
    return subprocess.Popen(['avahi-publish', '-s', bar['name'], '_panda-state._tcp', str(args.port),
                             'id=' + args.id, 'name=' + bar['name'], 'ver=' + VERSION],
                            stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)


if __name__ == '__main__':
    server = http.server.ThreadingHTTPServer(('0.0.0.0', args.port), Handler)
    threading.Thread(target=group_task, daemon=True).start()
    threading.Thread(target=paint_task, daemon=True).start()
    threading.Thread(target=follow_task, daemon=True).start()
    threading.Thread(target=mirror_task, daemon=True).start()
    pub = announce()
    log('Virtual bar %s (%s) at http://%s%s', bar['name'], args.id, my_ip(), '' if args.port == 80 else ':%d' % args.port)
    try:
        server.serve_forever()
    finally:
        if pub:
            pub.terminate()
