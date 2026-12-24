#!/usr/bin/env python3
# Tabs of the main menu, tested on the MiSTer itself, 1080p: python3 tabs_test.py <tabs> <rounds>
# Goes through all of them both ways, as with the shoulder buttons. Each time: the menu answers at once, the
# light piece slides to the next tab without standing still or going elsewhere, and all is there soon.
# Ends with 1 if something is not as it should be. Leave the menu open on the first tab
import fcntl, os, struct, sys, time

ANSWER, STILL, PLACES, PAUSE = 75, 300, 6, 50  # most ms, most ms, least, most ms
LEFT, RIGHT = 12, 13
PAGE, WIDE, TABS_Y = 0x3F3000, 1920 * 2, 128
UNDER = [200 + 53 * i for i in range(15)]

pad = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
fcntl.ioctl(pad, 0x40045564, 1)
for k in range(1, 120): fcntl.ioctl(pad, 0x40045565, k)
os.write(pad, struct.pack("80sHHHHi", b"test keys", 3, 0x1209, 0x7777, 1, 0) + bytes(4 * 64 * 4))
fcntl.ioctl(pad, 0x5501)
time.sleep(1.5)
fb = open("/dev/fb0", "rb", 0)

def key(k, down): os.write(pad, struct.pack("llHHi", 0, 0, 1, k, down) + struct.pack("llHHi", 0, 0, 0, 0, 0))
def row(y): fb.seek(PAGE + y * WIDE); return fb.read(WIDE)
def look(): return [row(y) for y in UNDER]

def piece():  # where the light piece begins: the longest bright run
    d = struct.unpack("<1920H", row(TABS_Y)); best = (0, 0); at = None
    for i in range(330, 1600):
        if (d[i] >> 5 & 63) > 40:
            if at is None: at = i
            if i - at > best[1] - best[0]: best = (at, i)
        else: at = None
    return best[0]

def change(k):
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
    return start, way, (first or 0) * 1000, last * 1000

menu = os.popen("pidof MiSTer_Frontend").read().split()
bad = 0
if menu:
    nice = int(open("/proc/%s/stat" % menu[0]).read().rsplit(")", 1)[1].split()[16])
    print("priority of the menu", nice); bad += nice > 0
for k in (RIGHT, LEFT):
    for i in range(int(sys.argv[1]) * int(sys.argv[2])):
        start, way, first, last = change(k)
        xs = [x for _, x in way]; end = xs[-1] if xs else start; steps = [start] + xs
        pause = max([b[0] - a[0] for a, b in zip(way, way[1:])] or [0]) * 1000
        wrong = [w for w, is_so in (("did not move", end == start), ("wrong way", any((b < a) if end > start else (b > a) for a, b in zip(steps, steps[1:]))), ("slow to answer", first > ANSWER),
            ("slow to finish", last > STILL), ("few steps", len(xs) < PLACES), ("stood still", pause > PAUSE)) if is_so]
        bad += bool(wrong)
        print("FAIL" if wrong else "ok  ", "right" if k == RIGHT else "left ", "%4d to %4d: answers in %d ms, all there in %d ms, %d steps, longest pause %d ms" % (start, end, first, last, len(xs), pause), ", ".join(wrong), flush=True)
        time.sleep(.3)
print(bad, "failures")
sys.exit(bool(bad))
