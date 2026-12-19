#!/usr/bin/env python3
"""A pretend Bambu Lab printer, for trying Panda State without a real one.

It does the two things a bar needs from a printer on the LAN:
  - announces itself every few seconds on UDP port 2021, with its serial and
    address, as Bambu Lab printers do (so the bar can find it, and follow it);
  - answers MQTT over TLS on port 8883: the sign-in (user bblp, the access
    code as password), the subscription, pushall, and pings, and sends a
    report every few seconds.

Standard library only, plus the openssl command for its self-signed
certificate. Example, for trying "Follow it to a new address":

  python3 fake_bambu.py --serial TESTPRINTER0001 --code 12345678
  python3 fake_bambu.py --serial TESTPRINTER0001 --no-mqtt          # announces only
  python3 fake_bambu.py --serial TESTPRINTER0001 --code 99999999    # turns the bar's code down

Nothing here is a real printer's serial or code: use made-up ones.
"""
import argparse
import json
import os
import socket
import ssl
import subprocess
import sys
import tempfile
import threading
import time

ap = argparse.ArgumentParser()
ap.add_argument('--serial', default='TESTPRINTER0001')
ap.add_argument('--code', default='12345678', help='the access code it takes')
ap.add_argument('--name', default='Pretend printer')
ap.add_argument('--model', default='N6', help='the model code it announces')
ap.add_argument('--address', default=None, help='the address it announces (default: its own)')
ap.add_argument('--no-mqtt', action='store_true', help='announce only: nothing answers on 8883')
ap.add_argument('--no-announce', action='store_true', help='answer on 8883 but stay quiet on 2021')
ap.add_argument('--every', type=float, default=3.0, help='seconds between announcements')
args = ap.parse_args()


def log(fmt, *a):
    print(time.strftime('%H:%M:%S ') + (fmt % a if a else fmt), flush=True)


def my_ip():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    try:
        s.connect(('192.0.2.1', 9))
        return s.getsockname()[0]
    finally:
        s.close()


ADDRESS = args.address or my_ip()


def announce():
    s = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    s.setsockopt(socket.SOL_SOCKET, socket.SO_BROADCAST, 1)
    msg = ('NOTIFY * HTTP/1.1\r\nHOST: 239.255.255.250:1990\r\nServer: UPnP/1.0\r\nLocation: %s\r\n'
           'NT: urn:bambulab-com:device:3dprinter:1\r\nUSN: %s\r\nCache-Control: max-age=1800\r\n'
           'DevModel.bambu.com: %s\r\nDevName.bambu.com: %s\r\nDevConnect.bambu.com: lan\r\nDevBind.bambu.com: free\r\n\r\n'
           % (ADDRESS, args.serial, args.model, args.name)).encode()
    while True:
        try:
            s.sendto(msg, ('255.255.255.255', 2021))
        except OSError as e:
            log('announce failed: %s', e)
        time.sleep(args.every)


def remaining(n):
    out = bytearray()
    while True:
        b = n % 128
        n //= 128
        out.append(b | (0x80 if n else 0))
        if not n:
            return bytes(out)


def mqtt_string(s):
    b = s.encode()
    return len(b).to_bytes(2, 'big') + b


def publish(conn, topic, payload):
    body = mqtt_string(topic) + json.dumps(payload).encode()
    conn.sendall(b'\x30' + remaining(len(body)) + body)


def read_packet(conn):
    head = conn.recv(1)
    if not head:
        return None, None
    mult, n = 1, 0
    while True:
        b = conn.recv(1)
        if not b:
            return None, None
        n += (b[0] & 127) * mult
        mult *= 128
        if not b[0] & 128:
            break
    body = b''
    while len(body) < n:
        more = conn.recv(n - len(body))
        if not more:
            return None, None
        body += more
    return head[0], body


def report():
    return {'print': {'command': 'push_status', 'gcode_state': 'IDLE', 'mc_percent': 0, 'mc_remaining_time': 0,
                      'bed_temper': 24.5, 'bed_target_temper': 0.0, 'nozzle_temper': 25.0, 'nozzle_target_temper': 0.0,
                      'print_error': 0, 'stg_cur': -1, 'layer_num': 0}}


def client(conn, who):
    topic = 'device/%s/report' % args.serial
    signed_in = False
    try:
        conn.settimeout(1.0)
        last = 0
        while True:
            try:
                kind, body = read_packet(conn)
            except socket.timeout:
                kind = 'tick'
            if kind is None:
                break
            if kind == 'tick':
                if signed_in and time.time() - last > 5:
                    publish(conn, topic, report())
                    last = time.time()
                continue
            t = kind >> 4
            if t == 1:   # CONNECT: protocol name, level, flags, keep-alive, client id, user, password
                i = 2 + int.from_bytes(body[0:2], 'big') + 4
                fields = []
                while i < len(body):
                    n = int.from_bytes(body[i:i + 2], 'big')
                    fields.append(body[i + 2:i + 2 + n].decode(errors='replace'))
                    i += 2 + n
                user, password = (fields + ['', '', ''])[1:3]
                ok = user == 'bblp' and password == args.code
                conn.sendall(bytes([0x20, 2, 0, 0 if ok else 5]))
                log('%s signed in: %s', who, 'taken' if ok else 'turned down (wrong code)')
                if not ok:
                    break
                signed_in = True
            elif t == 8:  # SUBSCRIBE
                conn.sendall(bytes([0x90, 3]) + body[0:2] + b'\x00')
            elif t == 3:  # PUBLISH from the bar: pushall or get_version
                n = int.from_bytes(body[0:2], 'big')
                payload = body[2 + n:]
                if b'pushall' in payload:
                    publish(conn, topic, report())
                    last = time.time()
                elif b'get_version' in payload:
                    publish(conn, topic, {'info': {'command': 'get_version', 'module': [
                        {'name': 'ota', 'product_name': args.name, 'sw_ver': '01.00.00.00'}]}})
            elif t == 12:  # PINGREQ
                conn.sendall(b'\xd0\x00')
            elif t == 14:  # DISCONNECT
                break
    except (OSError, ssl.SSLError) as e:
        log('%s: %s', who, e)
    finally:
        conn.close()
        log('%s gone', who)


def serve():
    folder = tempfile.mkdtemp()
    cert, key = os.path.join(folder, 'c.pem'), os.path.join(folder, 'k.pem')
    subprocess.run(['openssl', 'req', '-x509', '-newkey', 'rsa:2048', '-nodes', '-keyout', key, '-out', cert,
                    '-days', '2', '-subj', '/CN=' + args.serial], check=True, capture_output=True)
    ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
    ctx.load_cert_chain(cert, key)
    srv = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
    srv.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
    srv.bind(('0.0.0.0', 8883))
    srv.listen(4)
    while True:
        raw, addr = srv.accept()
        try:
            conn = ctx.wrap_socket(raw, server_side=True)
        except (OSError, ssl.SSLError) as e:
            log('TLS from %s failed: %s', addr[0], e)
            raw.close()
            continue
        threading.Thread(target=client, args=(conn, addr[0]), daemon=True).start()


log('Pretend printer %s at %s: %s, %s', args.name, ADDRESS,
    'announcing' if not args.no_announce else 'not announcing', 'answering on 8883' if not args.no_mqtt else 'not answering')
if not args.no_announce:
    threading.Thread(target=announce, daemon=True).start()
if not args.no_mqtt:
    threading.Thread(target=serve, daemon=True).start()
try:
    while True:
        time.sleep(3600)
except KeyboardInterrupt:
    sys.exit(0)
