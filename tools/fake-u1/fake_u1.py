"""A pretend Snapmaker U1, as far as a Panda State bar can tell: Moonraker's object query on port 7125.

Answers GET /printer/objects/query the way the U1's own Klipper and Moonraker do: only the objects asked for, an
empty object for one it does not have, four heads (extruder, extruder1..3) with the one in use in toolhead.extruder,
and print_task_config holding each head's filament. It runs a print over and over: a while idle, the start
(print_duration still 0), the print itself with the head changing every quarter, then complete.

    python tools/fake-u1/fake_u1.py [--port 7125] [--key SECRET] [--cycle 120]

Point a bar at it under Printer: "Klipper or Snapmaker U1", this computer's address, port 7125.
With --key, a request without X-Api-Key gets 401, as a Moonraker with logins on would answer.
"""
import argparse, http.server, json, time, urllib.parse

ap = argparse.ArgumentParser()
ap.add_argument('--port', type=int, default=7125)
ap.add_argument('--key', default='')
ap.add_argument('--cycle', type=float, default=120, help='seconds for one idle, print and finish round')
args = ap.parse_args()
started = time.time()

FILAMENT = {
    'filament_color_rgba': ['D3232AFF', '1E88E5FF', 'F5F0E1FF', 'FFFFFFFF'],
    'filament_exist': [True, True, True, False],
    'filament_type': ['PLA', 'PETG', 'PLA', 'NONE'],
}


def status():
    """Where the pretend print is, as Klipper would report every object the bar asks for."""
    t = (time.time() - started) % args.cycle
    idle, start, finish = args.cycle * 0.15, args.cycle * 0.10, args.cycle * 0.15
    run = args.cycle - idle - start - finish
    duration, progress, state, head = 0.0, 0.0, 'standby', 0
    if t >= idle + start + run:
        state, progress, duration = 'complete', 1.0, run
    elif t >= idle + start:
        state = 'printing'
        progress = (t - idle - start) / run
        duration = t - idle - start
        head = min(3, int(progress * 4)) % 3          # heads 0, 1 and 2 have filament
    elif t >= idle:
        state = 'printing'                             # the start G-code: homing, heating, levelling
    hot = state == 'printing'
    heads = {}
    for i in range(4):
        name = 'extruder' if i == 0 else 'extruder%d' % i
        target = 220.0 if hot and i == head else 0.0
        heads[name] = {'temperature': target - 0.4 if target else 27.0, 'target': target}
    return {
        'webhooks': {'state': 'ready'},
        'print_stats': {'state': state, 'print_duration': duration},
        'display_status': {'progress': progress},
        'virtual_sdcard': {'progress': progress},
        'heater_bed': {'temperature': 59.8 if hot else 26.0, 'target': 60.0 if hot else 0.0},
        'toolhead': {'extruder': 'extruder' if head == 0 else 'extruder%d' % head},
        'print_task_config': FILAMENT,
        **heads,
    }


class Handler(http.server.BaseHTTPRequestHandler):
    def do_GET(self):
        url = urllib.parse.urlsplit(self.path)
        if args.key and self.headers.get('X-Api-Key') != args.key:
            return self.answer(401, {'error': {'code': 401, 'message': 'Unauthorized'}})
        if url.path != '/printer/objects/query':
            return self.answer(404, {'error': {'code': 404, 'message': 'Not Found'}})
        everything, wanted = status(), {}
        for name, fields in urllib.parse.parse_qs(url.query, keep_blank_values=True).items():
            obj = everything.get(name, {})                 # an object the printer lacks comes back empty
            keep = [f for f in fields[0].split(',') if f] if fields and fields[0] else None
            wanted[name] = {k: v for k, v in obj.items() if keep is None or k in keep}
        self.answer(200, {'result': {'eventtime': time.monotonic(), 'status': wanted}})

    def answer(self, code, doc):
        body = json.dumps(doc).encode()
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, fmt, *a):
        s = status()
        print('%s  %s %3d%%  head %s' % (self.address_string(), s['print_stats']['state'],
                                        round(s['display_status']['progress'] * 100), s['toolhead']['extruder']))


print('Pretend Snapmaker U1 on port %d%s' % (args.port, ', API key required' if args.key else ''))
http.server.ThreadingHTTPServer(('', args.port), Handler).serve_forever()
