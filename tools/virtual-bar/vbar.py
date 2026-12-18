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
import argparse, colorsys, copy, http.server, json, math, os, random, shutil, socket, subprocess, threading, time, urllib.request

ap = argparse.ArgumentParser()
ap.add_argument('--page', required=True, help='firmware/src/page.h')
ap.add_argument('--name', default='VirtualBar')
ap.add_argument('--id', default='panda_v1rt01', help='up to 13 characters')
ap.add_argument('--port', type=int, default=80)
ap.add_argument('--state-file', default=None, help='where its settings and group are kept between runs')
ap.add_argument('--no-announce', action='store_true')
args = ap.parse_args()
VERSION = '0.7.32-virtual'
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
        'doorEndsFinish': True, 'pauseError': False, 'cool': {'minutes': 10, 'target': 35},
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
bar = {'name': args.name, 'config': default_config(), 'rev': 0, 'members': []}
if os.path.exists(STATE_FILE):
    try:
        bar.update(json.load(open(STATE_FILE)))
    except (OSError, ValueError):
        pass
bar['config'].get('states', {}).pop('off', None)   # a real bar has no look of its own for off: it is dark
for m in bar['members']:
    m.update({'tellList': False, 'tellLook': False, 'fails': 0, 'retryAt': 0, 'seenAt': 0, 'why': ''})
logs = []
preview = {'state': None, 'kind': None, 'until': 0}
group = {'job': None, 'arg': '', 'msg': '', 'dirtyAt': None, 'body': '', 'pulled': None, 'pulledAt': 0}
scan = {'done': False, 'busy': False, 'bars': []}


def log(text, *a):
    line = '%d:%02d:%02d %s' % (int(time.time() - started) // 3600, int(time.time() - started) // 60 % 60, int(time.time() - started) % 60, text % a if a else text)
    with lock:
        logs.append(line)
        del logs[:-200]
    print(line, flush=True)


def save():
    with lock:
        keep = {'name': bar['name'], 'config': bar['config'], 'rev': bar['rev'],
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


def shown():
    """What the strip shows now: the state, where it came from, how far along, and the look."""
    name, pct, bed, frac = printer_now()
    source, kind = 'printer', None
    if preview['state'] and time.time() < preview['until']:
        name, source, kind = preview['state'], 'preview', preview['kind']
    cfg = bar['config']
    lk = dict(cfg['states'].get(name, look('#000000', '#000000', 'solid')))
    if name == 'error' and kind and cfg.get('errorKinds', {}).get(kind, {}).get('on'):
        lk.update({k: v for k, v in cfg['errorKinds'][kind].items() if k in ('colour', 'effect')})
    fill = pct / 100 if name == 'printing' else (1 - frac if name == 'cooling' else frac)
    return name, source, pct, bed, lk, fill, kind


def rgb(hexs):
    h = (hexs or '#000000').lstrip('#')
    try:
        return [int(h[i:i + 2], 16) for i in (0, 2, 4)]
    except ValueError:
        return [0, 0, 0]


def mix(a, b, f):
    return [a[i] + (b[i] - a[i]) * f for i in range(3)]


def frame():
    name, source, pct, bed, lk, fill, kind = shown()
    cfg = bar['config']
    if name == 'off' or not lk.get('on', True):
        return '0' * (LEDS * 6)
    c1, c2 = rgb(lk.get('colour')), rgb(lk.get('colour2'))
    eff, speed = lk.get('effect', 'solid'), max(1, lk.get('speed', 50))
    t = time.time() * (0.3 + speed / 35)
    px = []
    for i in range(LEDS):
        x = i / (LEDS - 1)
        if eff == 'solid':
            c = c1
        elif eff in ('breathe', 'fade', 'candle', 'heartbeat'):
            c = mix([0, 0, 0], c1, 0.2 + 0.8 * math.sin(t * 1.5) ** 2)
        elif eff in ('fill', 'stack'):
            c = c1 if x <= fill else mix([0, 0, 0], c2, 0.25)
        elif eff in ('flash', 'strobe', 'lightning'):
            c = c1 if int(t * (4 if eff == 'strobe' else 2)) % 2 else [0, 0, 0]
        elif eff in ('chase', 'theatre', 'scroll', 'rain', 'drip'):
            c = c1 if (i + int(t * 6)) % 5 < 2 else mix([0, 0, 0], c2, 0.3)
        elif eff in ('scanner', 'meteor', 'bounce', 'juggle', 'highlight', 'ripple'):
            pos = (math.sin(t) + 1) / 2 * (LEDS - 1)
            c = mix(mix([0, 0, 0], c2, 0.2), c1, max(0, 1 - abs(i - pos) / 3))
        elif eff in ('rainbow', 'plasma', 'aurora'):
            c = [v * 255 for v in colorsys.hsv_to_rgb((x + t * 0.1) % 1, 1, 1)]
        elif eff in ('gradient', 'waves', 'lava'):
            c = mix(c1, c2, (math.sin(x * 6 + t) + 1) / 2)
        else:  # twinkle, sparkle, fire, fireworks, dissolve and the rest: specks of the colour on the second
            random.seed(int(t * 4) * 100 + i)
            c = c1 if random.random() < 0.3 else mix([0, 0, 0], c2, 0.3)
        px.append(c)
    level = cfg.get('brightness', 100) / 100
    return ''.join('%02x%02x%02x' % tuple(max(0, min(255, int(v * level))) for v in c) for c in px)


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
        'heap': 90000, 'heapBlock': 70000, 'ip': my_ip(), 'hostname': bar['name'], 'hostnameDefault': 'PandaStatusP2',
        'rssi': -55, 'setupNetwork': False, 'wifiName': 'Virtual network', 'wifiConnected': True,
        'ap': {'up': False, 'always': False, 'ssid': 'PandaP2-Setup', 'ip': '192.168.4.1', 'clients': 0, 'defaultPassword': ''},
        'onTrial': False, 'leds': LEDS, 'board': 'p2', 'boardName': 'Panda Status P2', 'boardHow': 'owner',
        'state': name, 'source': source, 'lightOff': False, 'id': args.id,
        'group': {'rev': bar['rev'], 'busy': group['job'] is not None, 'message': group['msg'], 'members': members},
        'said': name, 'progress': pct, 'previewing': source == 'preview', 'linkAge': 1, 'mode': cfg.get('mode', 'status'),
        'clock': {'known': True, 'now': time.strftime('%H:%M'), 'dark': False},
        'addons': [], 'addonShowing': None,
        'addonFile': {'from': '', 'url': '', 'id': '', 'name': '', 'author': '', 'description': '', 'kind': 'none', 'loading': False, 'error': ''},
        'library': [], 'librarySlots': 6,
        'update': {'phase': 'current', 'latest': 'v0.7.32', 'percent': 0, 'message': '', 'page': '', 'auto': False,
                   'repo': 'ImSammyTTV/Panda-State', 'checkedAgo': 60},
        'homeAssistant': {'on': False, 'host': '', 'port': 1883, 'user': '', 'hasPassword': False, 'prefix': 'homeassistant',
                          'connected': False, 'error': '', 'topic': 'panda/' + args.id, 'manual': False},
        'mic': {'found': True, 'running': True, 'blocked': False, 'db': -50.0, 'level': 0.0}, 'buttonDown': False,
        'printer': {'paired': True, 'type': 'bambu', 'ip': '192.0.2.10', 'serial': 'VIRTUAL0000000', 'model': 'Virtual printer',
                    'port': 8883, 'hasKey': False, 'connected': True, 'error': '', 'errorKind': kind or '', 'gcode': '',
                    'percent': pct, 'bed': bed, 'state': pstate,
                    'filament': {'colour': '#F7F3F0', 'type': 'PLA', 'loaded': True},
                    'trays': [{'tray': 0, 'colour': '#F330F9', 'type': 'PLA'}, {'tray': 1, 'colour': '#30C0F9', 'type': 'PETG'}]},
        'slot': 'app0', 'otherSlot': {'label': 'app1', 'project': 'arduino-lib-builder', 'version': '', 'built': '', 'board': 'all',
                                      'panda': VERSION, 'ours': True},
        'frame': frame(), 'effects': EFFECTS, 'config': cfg,
    }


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


def group_task():
    while True:
        time.sleep(0.3)
        if scan.get('wanted'):
            scan['wanted'] = False
            scan['busy'] = True
            scan['bars'] = find_bars()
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
def page():
    s = open(args.page, encoding='utf-8').read()
    a = s.index('R"HTML(') + 7
    return s[a:s.index(')HTML"', a)].encode('utf-8')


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
        if path == '/api/wifi/scan':
            return self.json({'networks': [{'ssid': 'Virtual network', 'rssi': -52, 'open': False},
                                           {'ssid': 'Next door', 'rssi': -78, 'open': False},
                                           {'ssid': 'Cafe guest', 'rssi': -84, 'open': True}]})
        self.send(404, 'text/plain', b'Not on a virtual bar')

    def do_POST(self):
        path = self.path.partition('?')[0]
        doc = self.body()
        if doc is None:
            return self.result(False, 'Body must be JSON')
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
            preview.update({'state': doc['state'], 'kind': doc.get('kind'), 'until': time.time() + (doc.get('seconds') or 8)})
            return self.result(True)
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
    pub = announce()
    log('Virtual bar %s (%s) at http://%s%s', bar['name'], args.id, my_ip(), '' if args.port == 80 else ':%d' % args.port)
    try:
        server.serve_forever()
    finally:
        if pub:
            pub.terminate()
