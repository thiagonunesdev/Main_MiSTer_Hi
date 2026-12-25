#!/usr/bin/env python3
# Tabs of the main menu, tested on the MiSTer itself, in any resolution: python3 tabs_test.py <tabs> <rounds>
# Goes through all of them both ways, as with the shoulder buttons. Each time: the menu answers at once, the
# light piece slides to the next tab without standing still or going elsewhere, once in each picture of the
# screen, and all is there soon.
# Ends with 1 if something is not as it should be. Leave the menu open on the first tab
import fcntl, mmap, os, re, struct, sys, time

ANSWER, STILL, PLACES, PAUSE, UNEVEN = 75, 300, 6, 50, 1  # most ms, most ms, least, most ms, most pictures without a step or with two
LEFT, RIGHT = 12, 13
W, H = map(int, open("/sys/class/graphics/fb0/virtual_size").read().split(","))
AT = W * H * 2
WIDE = W * 2
UNDER = [H // 5 + H * i // 21 for i in range(15)]

pad = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
fcntl.ioctl(pad, 0x40045564, 1)
for k in range(1, 120): fcntl.ioctl(pad, 0x40045565, k)
os.write(pad, struct.pack("80sHHHHi", b"test keys", 3, 0x1209, 0x7777, 1, 0) + bytes(4 * 64 * 4))
fcntl.ioctl(pad, 0x5501)
time.sleep(1.5)
fb = open("/dev/fb0", "rb", 0)  # tells of the pictures; the page itself is read where the scaler reads it
page = mmap.mmap(os.open("/dev/mem", os.O_RDONLY | os.O_SYNC), W * H * 2, mmap.MAP_SHARED, mmap.PROT_READ, offset=0x22000000 + (AT & ~4095))

# When the pictures of the screen begin. Only while the menu is still: just one program at a time is told
def beats(n):
    o = []
    for i in range(n): fcntl.ioctl(fb, 0x40044620, struct.pack("I", 0)); o.append(time.time())
    return o
many = beats(121); EACH = sorted((b - a) / 60 for a, b in zip(many, many[60:]))[30]

def key(k, down): os.write(pad, struct.pack("llHHi", 0, 0, 1, k, down) + struct.pack("llHHi", 0, 0, 0, 0, 0))
def row(y): return page[y * WIDE:(y + 1) * WIDE]
def look(): return [row(y) for y in UNDER]

def piece():  # where the light piece begins: the longest bright run
    d = struct.unpack("<%dH" % W, row(TABS_Y)); best = (0, 0); at = None
    for i in range(FROM, TO):
        if (d[i] >> 5 & 63) > 40:
            if at is None: at = i
            if i - at > best[1] - best[0]: best = (at, i)
        else: at = None
    return best[0]

# Where the tabs are, as fe_size() and FeView::main_menu() work it out
def tabs():
    o = dict(l.strip().split("=", 1) for l in open("/media/fat/frontend/options.txt") if "=" in l)
    size, narrow = int(o.get("menu_size", 1)), int(o.get("narrow_menu", 2))
    high = 1 if H < 320 else 2 if H < 640 else 3 if H < 960 else 4 if H < 1280 else 5
    d = max(1, min(W >> 9, high)); l = min(high, 2 if d == 1 else d * (2 if W < H else 1) * 3 // 2)
    dot, line = d * 8, l * 8  # in eighths
    if d > 1 and l > 1 and size == 2: dot, line = (dot - 8, line - 8) if d > 2 else (11, 16) if l == 3 else (12, l * 6)
    if d > 1 and l > 1 and size == 1: dot, line = (dot - 4, line - 4) if d > 2 else (13, 18) if l == 3 else (14, l * 7)
    cols, rows, w = W * 8 // dot, H * 8 // line, 500 - 25 * narrow
    y, x = (rows - max(208, min(240, rows - 26))) // 2 + 17, (cols - w) // 2 + 24
    return (y * 2 + 1) * line // 16, x * dot // 8 - 1, (x + w - 48) * dot // 8 + 2

def change(k):
    phase = min(b - i * EACH for i, b in enumerate(beats(6)))  # the least late
    start, below, t, up, way, first, last, n = piece(), look(), time.time(), False, [], None, 0, 0
    key(k, 1)
    while time.time() - t < .8:
        now = time.time() - t
        if not up and now > .05: key(k, 0); up = True
        x = piece()
        if x != (way[-1][1] if way else start): way.append((now, x)); first = first or now; last = now
        n += 1
        if n % 3 == 0:
            q = look()
            if q != below: below = q; last = time.time() - t; first = first or last
    at = [(t + w - phase) / EACH for w, _ in way]  # in pictures
    places = [a % 1 for a in at[1:]]
    turn = min((sum((((p - q + .5) % 1) - .5) ** 2 for p in places), q) for q in [i / 50 for i in range(50)])[1] if places else 0  # where in the picture it usually moves
    seen = [int(a - turn + .5) for a in at[1:]]
    uneven = (seen[-1] - seen[0] + 1 - len(set(seen))) + (len(seen) - len(set(seen))) if seen else 0
    return start, way, (first or 0) * 1000, last * 1000, uneven, turn * EACH * 1000

TABS_Y, FROM, TO = tabs()
print("page %dx%d, tabs on line %d from %d to %d" % (W, H, TABS_Y, FROM, TO))
menu = os.popen("pidof MiSTer_Frontend").read().split()
bad = 0
if menu:
    nice = int(open("/proc/%s/stat" % menu[0]).read().rsplit(")", 1)[1].split()[16])
    print("priority of the menu", nice); bad += nice > 0
for k in (RIGHT, LEFT):
    for i in range(int(sys.argv[1]) * int(sys.argv[2])):
        start, way, first, last, uneven, when = change(k)
        xs = [x for _, x in way]; end = xs[-1] if xs else start; steps = [start] + xs
        pause = max([b[0] - a[0] for a, b in zip(way, way[1:])] or [0]) * 1000
        wrong = [w for w, is_so in (("did not move", end == start), ("wrong way", any((b < a) if end > start else (b > a) for a, b in zip(steps, steps[1:]))), ("slow to answer", first > ANSWER),
            ("slow to finish", last > STILL), ("few steps", len(xs) < PLACES), ("stood still", pause > PAUSE), ("not even", uneven > UNEVEN)) if is_so]
        bad += bool(wrong)
        print("FAIL" if wrong else "ok  ", "right" if k == RIGHT else "left ", "%4d to %4d: answers in %d ms, all there in %d ms, %d steps, longest pause %d ms, %d pictures uneven, drawn %.1f ms into it" % (start, end, first, last, len(xs), pause, uneven, when), ", ".join(wrong), flush=True)
        time.sleep(.3)
print(bad, "failures")
sys.exit(bool(bad))
