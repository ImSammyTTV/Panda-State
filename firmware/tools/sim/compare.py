"""compare.py, run in the folder holding one-<board>.lights for each board and one-unknown.lights (lights.py makes them,
or host.py all but the last). Checks each against what the picture should come out as, worked out here on its own, and
the P2's and the RGB Controller's against reference/: what the per-board builds of 0.7.32 asked of the drivers, captured
the same way. (The other two builds of then sent a set length without the dark LEDs past it that 1.5.4 adds.)"""
import os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
P = [(10 + i, 100 + i, 200 + i) for i in range(25)]
GREYS = [(255 - i * 10, 255 - i * 10, 255 - i * 10 - (i % 3 == 2)) for i in range(25)]   # every third one not quite a grey
def where(name): return os.path.join(here, "reference", name + ".lights") if name.startswith("old-") else name + ".lights"
def wire(order, rgb): return [rgb["RGB".index(c)] for c in order]
def strip(n, order, reversed_, white, P=P, lux=False):   # white: None, "last" or "first"; lux: greys go to the white LED alone
    out = [None] * n
    for j in range(n):
        i = j if n == 25 else min(24, j * 25 // n)
        out[n - 1 - j if reversed_ else j] = bytes([0, 0, 0, P[i][0]]) if lux and len(set(P[i])) == 1 else bytes(([0] if white == "first" else []) + wire(order, P[i]) + ([0] if white == "last" else []))
    return b"".join(out).hex()
def pwm(order, split, reversed_, P=P):
    duties = []
    for s in range(2):
        a, b = (0, 25)
        if split: a, b = (0, 13) if s == 0 else (12, 25)
        if reversed_ and split: a, b = 25 - b, 25 - a
        n = max(1, b - a)
        duties += wire(order, [sum(P[i][c] for i in range(a, b)) // n for c in range(3)])
    return duties
GREY_CASES = {"white and greys": (None, 0), "white and greys, reversed": (None, 1), "white and greys, colour order BRG": ("BRG", 0)}
OWN = {"p2": 25, "status": 25, "lux": 16, "popstatus": 27, "aura": 60, "auramini": 42, "creator": 25}
# An own board's kinds of strip: the colour order each starts with, and where its white byte is, if it has one.
KINDS = {"ws2812": ("GRB", None), "ws2815": ("GRB", None), "ws2811": ("BRG", None), "cob": ("BRG", None), "sk6812w": ("GRB", "last"), "ws2814": ("RGB", "first"), "ws2814l": ("RGB", "last")}
OWNS = ["own-" + k for k in KINDS] + ["own-power"]   # the last: the usual kind, and a power pin (10)
for k in OWNS: OWN[k] = 25
PIN = {"aura": 0, "auramini": 0, **{k: 3 for k in OWNS}}   # the rest on 5; host.py puts an own board's strip on 3
POWER = os.environ.get("SIM_POWER", "10")   # the power pin of "own-power": 10 is one of the flash's on a classic ESP32
SPARE = 6   # dark LEDs past a set length
def expected(board, old):
    """The driver calls each case should make, as the capture prints them. old: a build of 0.7.32, without the spare dark LEDs and without the owner's own number."""
    e = {}
    if board == "rgb":
        for case, (o, sp, rv) in {"as built": ("RGB", 0, 0), "reversed": ("RGB", 0, 1), "colour order BRG": ("BRG", 0, 0),
                                  "split in two": ("RGB", 1, 0), "split in two, reversed": ("RGB", 1, 1)}.items():
            e[case] = ["pwm write channel=%d duty=%d" % (c, d) for c, d in enumerate(pwm(o, sp, rv))]
        for case, (o, rv) in ({} if old else GREY_CASES).items(): e[case] = ["pwm write channel=%d duty=%d" % (c, d) for c, d in enumerate(pwm(o or "RGB", 0, rv, GREYS))]
        e["dark"] = ["pwm write channel=%d duty=0" % c for c in range(6)]
        return e
    usual, white = KINDS.get(board[4:], ("GRB", "last" if board == "lux" else None))
    own, aura, plugged, on = OWN[board], board in ("aura", "auramini"), board in ("status", "lux", "creator") or board.startswith("own-"), PIN.get(board, 5)
    size = 4 if white else 3
    call = lambda pin, n, data: "strip pin=%d 800kHz=1 bytes=%d %s" % (pin, n * size, data)
    def sent(lit, own_now):
        if old: return lit
        return max(lit + SPARE, own_now) if plugged or lit != own_now else lit
    wires = {}   # how many are being sent, and what each case comes to
    now = [sent(own, own)]
    def show(case, lit, o=usual, rv=0, own_now=None):
        n = sent(lit, own if own_now is None else own_now); calls = []
        # A change of length first sends darkness down the length it was, so no LED past the new end is left lit.
        if n != now[0]: calls.append(call(on, now[0], "00" * now[0] * size)); now[0] = n
        calls.append(call(on, n, strip(lit, o, rv, white) + "00" * (n - lit) * size))
        if aura: calls.append(call(1, 9, strip(9, o, rv, white)))
        wires[case] = calls
    show("as built", own); show("reversed", own, rv=1); show("colour order BRG", own, "BRG")
    if plugged:
        show("strip of 40", 40, own_now=40); show("strip of 40, reversed", 40, rv=1, own_now=40); show("strip of 8", 8, own_now=8); show("strip back to its own length", own)
    if not old:
        show("set to 40 LEDs", 40); show("set to 12 LEDs", 12); show("set to 8 LEDs", 8); show("set to 8 LEDs, reversed", 8, rv=1); show("back to its own number", own)
        Q = [[(30 + i + d, 70 + i + d, 110 + i + d) for i in range(25)] for d in (0, 1)]   # what the first two segments have for a picture of their own
        cut = lambda size, total, first=0, P=P: [P[i if total == 25 else min(24, i * 25 // total)] for i in range(first, first + size)]
        def parts(case, lit, rv=0):   # lit: the colours along the strip, worked out by hand for each case
            n = sent(own, own); row = [bytes(([0] if white == "first" else []) + wire(usual, c) + ([0] if white == "last" else [])) for c in (lit[::-1] if rv else lit)]
            assert len(row) == own
            wires[case] = [call(on, n, b"".join(row).hex() + "00" * (n - own) * size)] + ([call(1, 9, strip(9, usual, rv, white))] if aura else [])
        dark, state = (0, 0, 0), (7, 8, 9)
        parts("two bars, the second reversed", cut(5, 5) + cut(own - 5, own - 5)[::-1])
        corner = cut(5, own - 3) + [dark] * 3 + cut(own - 8, own - 3, 5)
        parts("round a corner", corner); parts("round a corner, reversed", corner, 1)
        parts("a bar, then music reversed", cut(6, 6) + cut(own - 6, own - 6, P=Q[1])[::-1])
        parts("an effect, the state, two bars", cut(4, 4, P=Q[0]) + [state] * 6 + cut(2, 2)[::-1] + cut(own - 12, own - 12))
        parts("a segment past the end", cut(own, own)); show("one bar again", own)
        for case, (o, rv) in GREY_CASES.items():
            n = sent(own, own)
            wires[case] = [call(on, n, strip(own, o or usual, rv, white, GREYS, board == "lux") + "00" * (n - own) * size)] + ([call(1, 9, strip(9, o or usual, rv, white, GREYS))] if aura else [])
    n = sent(own, own)
    wires["dark"] = [call(on, n, "00" * n * size)] + ([call(1, 9, "00" * 27)] if aura else [])
    return wires
START = {"rgb": ["pin 7 mode=3", "pin 7 write=1"] + sum((["pwm setup channel=%d hz=5000 bits=8" % c, "pwm pin=%d channel=%d" % (p, c), "pwm write channel=%d duty=0" % c] for c, p in ((0, 10), (1, 1), (2, 4))), [])
                + ["pin 8 mode=3", "pin 8 write=1"] + sum((["pwm setup channel=%d hz=5000 bits=8" % c, "pwm pin=%d channel=%d" % (p, c), "pwm write channel=%d duty=0" % c] for c, p in ((3, 6), (4, 0), (5, 5))), [])}
def read(name):
    lines = [l[4:] for l in open(where(name)).read().split("\n") if l.startswith("SIM ") and not l.startswith("SIM board:")]
    assert lines[-1] == "done", name + " did not finish"
    begin = lines.index("outBegin"); cases = {}; cur = None; start = []
    for l in lines[begin + 1:-1]:
        if l.startswith("case: "): cur = l[6:]; cases[cur] = []
        elif cur is None: start.append(l)
        else: cases[cur].append(l)
    return lines[:begin], start, cases
ok = True; missing = []
for board, env in (("p2", "panda"), ("status", "status"), ("lux", "lux"), ("rgb", "rgb"), ("popstatus", None), ("aura", None), ("auramini", None), ("creator", None), *((k, None) for k in OWNS)):
    for build in (["old-" + env] if env else []) + ["one-" + board]:
        exp = expected(board, build.startswith("old-"))
        if not os.path.exists(where(build)): print("%-12s (no capture)" % build); missing.append(build); continue
        before, start, cases = read(build)
        bad = [c for c in exp if cases.get(c) != exp[c]] + [c for c in cases if c not in exp]
        powered = board != "own-power" or start[:2] == ["pin %s mode=3" % POWER, "pin %s write=1" % POWER]   # before anything else
        if board == "own-power": start = start[2:]
        if board == "rgb": startok = start == START["rgb"]
        elif board in ("aura", "auramini"): startok = start == ["pin 1 mode=3", "pin 1 write=0", "strip pin=1 800kHz=1 bytes=27 " + "00" * 27, "pin 0 mode=3", "pin 0 write=0", "strip pin=0 800kHz=1 bytes=%d %s" % (OWN[board] * 3, "00" * OWN[board] * 3)]
        else: startok = start[:2] == ["pin %d mode=3" % PIN.get(board, 5), "pin %d write=0" % PIN.get(board, 5)] and len(start) == 3 and start[2].startswith("strip pin=%d 800kHz=1 bytes=" % PIN.get(board, 5)) and set(start[2].split()[-1]) == {"0"}
        startok = startok and powered; ok &= not bad and startok and not before
        print("%-12s start-up %s | %d pictures, %s | pins touched before the lights start: %s" % (build, "as expected" if startok else "NOT as expected: %s" % start, len(cases), "all as worked out" if not bad else "WRONG: %s" % bad, before or "none"))
    if board not in ("p2", "rgb"): continue
    a, b = where("old-" + env), where("one-" + board)
    if os.path.exists(a) and os.path.exists(b):
        was, is_ = read("old-" + env), read("one-" + board)
        same = was[:2] == is_[:2] and all(is_[2].get(c) == was[2][c] for c in was[2]); ok &= same
        print("   %s: one-file build and per-board build ask the drivers for %s" % (board, "exactly the same, line for line" if same else "DIFFERENT THINGS"))
if os.path.exists("one-unknown.lights"):
    lines = [l for l in open("one-unknown.lights").read().split("\n") if l.startswith("SIM ") and not l.startswith("SIM case") and not l.startswith("SIM board:") and l not in ("SIM outBegin", "SIM done")]
    ok &= not lines
    print("board unknown: driver calls made: %s" % (lines or "none at all"))
extra = [f[4:-7] for f in os.listdir(".") if f.startswith("one-own-") and f.endswith(".lights") and f[4:-7] not in OWNS]   # a kind of strip nobody has worked out the pictures of
if extra: print("no pictures worked out for: %s" % ", ".join(extra)); ok = False
if missing and "--some" not in sys.argv: ok = False   # --some: the emulator run, which has only the boards it was asked for
print("ALL GOOD" if ok else "SOMETHING IS WRONG, OR NOT ALL WAS CHECKED")
sys.exit(0 if ok else 1)
