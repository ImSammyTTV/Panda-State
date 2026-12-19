"""Compresses the page and the API description at build time.

page.h (the R"HTML( ... )HTML" string) and API_DOC in main.cpp (R"JSON( ... )JSON") stay the
files to edit; nothing includes page.h any more. Before every build this writes
$BUILD_DIR/web/web_gz.h with both as gzip bytes, which main.cpp sends with
Content-Encoding: gzip (sendGz). The header is only rewritten when it changes.

The page is compressed exactly as written, so what a browser unpacks is page.h byte for byte
(the virtual bar serves the same page). API_DOC loses only the blank space between its JSON
tokens, checked to be the same JSON.

Run by hand to see the numbers:
  python web_gz.py [--src firmware/src]
"""
import gzip
import json
import os
import re
import sys
import zlib


class WebGzError(Exception):
    pass


# Back-references reach at most this far (deflate's own limit is 32 KB). A client that does not take gzip
# gets it unpacked on the bar through a buffer of this size: 8 KB costs about 8 KB more flash than
# 32 KB, but needs no 32 KB block of memory free in one piece, which the bar often has not.
WINDOW_BITS = 13


def gzip_bytes(data):
    """The smallest gzip zlib makes (level 9, every memLevel) within WINDOW_BITS, with a fixed 10-byte
    header (no name, mtime 0) so main.cpp's fallback can find the deflate data at offset 10."""
    best = None
    for mem in range(1, 10):
        for strategy in (zlib.Z_DEFAULT_STRATEGY, zlib.Z_FILTERED):
            c = zlib.compressobj(9, zlib.DEFLATED, -WINDOW_BITS, mem, strategy)
            d = c.compress(data) + c.flush()
            if best is None or len(d) < len(best):
                best = d
    blob = (b'\x1f\x8b\x08\x00\x00\x00\x00\x00\x02\xff' + best
            + (zlib.crc32(data) & 0xffffffff).to_bytes(4, 'little') + len(data).to_bytes(4, 'little'))
    if gzip.decompress(blob) != data:
        raise WebGzError('gzip check failed')
    return blob


def minify_json(text):
    """Blank space outside strings taken out; checked to be the same JSON."""
    pieces = re.split(r'("(?:\\.|[^"\\])*")', text)
    for k in range(0, len(pieces), 2):
        pieces[k] = re.sub(r'\s+', '', pieces[k])
    out = ''.join(pieces)
    if json.loads(out) != json.loads(text):
        raise WebGzError('API_DOC changed when its blank space was taken out')
    return out


def raw_string(text, tag, after):
    a = text.index(after)
    a = text.index('R"%s(' % tag, a) + len(tag) + 3
    return text[a:text.index(')%s"' % tag, a)]


def c_array(name, data):
    rows = [','.join('0x%02x' % b for b in data[k:k + 24]) for k in range(0, len(data), 24)]
    return ('static const uint8_t %s_GZ[] PROGMEM = {\n%s\n};\n' % (name, ',\n'.join(rows))
            + 'static const size_t %s_GZ_LEN = sizeof %s_GZ;\n' % (name, name))


def build(src):
    page = raw_string(open(os.path.join(src, 'page.h'), encoding='utf-8').read(), 'HTML', 'PAGE[]')
    api = minify_json(raw_string(open(os.path.join(src, 'main.cpp'), encoding='utf-8').read(), 'JSON', 'API_DOC[]'))
    page_b, api_b = page.encode('utf-8'), api.encode('utf-8')
    pg, ag = gzip_bytes(page_b), gzip_bytes(api_b)
    header = ('/* Made by web_gz.py before each build, from page.h and API_DOC in main.cpp: do not edit. */\n'
              '#pragma once\n#include <Arduino.h>\n'
              + '#define WEB_GZ_WINDOW %d\n' % (1 << WINDOW_BITS)
              + c_array('PAGE', pg) + 'static const size_t PAGE_RAW_LEN = %d;\n' % len(page_b)
              + c_array('API_DOC', ag) + 'static const size_t API_DOC_RAW_LEN = %d;\n' % len(api_b))
    stats = 'page %d -> gzip %d; API_DOC %d -> gzip %d' % (len(page_b), len(pg), len(api_b), len(ag))
    return header, stats


def write_if_changed(path, text):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    try:
        if open(path, encoding='utf-8').read() == text:
            return False
    except OSError:
        pass
    with open(path, 'w', encoding='utf-8', newline='\n') as f:
        f.write(text)
    return True


try:
    Import('env')  # noqa: F821  (PlatformIO runs this file with SCons, which defines Import)
except NameError:
    env = None

if env is not None:
    try:
        header, stats = build(env.subst('$PROJECT_SRC_DIR'))
    except (WebGzError, ValueError) as e:
        sys.exit('web_gz.py: %s' % e)
    out = os.path.join(env.subst('$BUILD_DIR'), 'web')
    write_if_changed(os.path.join(out, 'web_gz.h'), header)
    env.Append(CPPPATH=[out])
    print('web_gz.py: ' + stats)
elif __name__ == '__main__':
    import argparse
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--src', default=os.path.join(os.path.dirname(os.path.abspath(__file__)), 'src'))
    ap.add_argument('--header-out', help='write the generated header here too')
    a = ap.parse_args()
    header, stats = build(a.src)
    print(stats)
    if a.header_out:
        write_if_changed(a.header_out, header)
