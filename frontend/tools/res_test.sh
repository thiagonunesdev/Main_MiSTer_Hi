#!/bin/sh
# On the MiSTer, main menu open: sh res_test.sh <folder for the pictures> <size: 0 large, 1 medium, 2 small> <video_mode> ...
# Shows the menu in each of these resolutions and takes pictures of it. Neither MiSTer.ini nor the options are
# changed: copies in the memory lie over them, and are taken away at the end, however it ends.
D=$1; SMALL=$2; shift 2
INI=/media/fat/MiSTer.ini; OPT=/media/fat/frontend/options.txt; T=/tmp/res_test
[ "$(cat /tmp/CORENAME)" = MENU ] || { echo "not in the main menu"; exit 1; }
mkdir -p "$D" $T; WAS=$(md5sum < $INI); WASO=$(md5sum < $OPT); UP=$(cut -d. -f1 /proc/uptime); BAD=0
program() { pidof MiSTer_Frontend | cut -d' ' -f1; }
load() { OLD=$(program); rm -f /tmp/frontend_state; echo 'load_core menu.rbf' > /dev/MiSTer_cmd; N=0; while [ $N -lt 100 ]; do sleep .1; N=$((N + 1)); P=$(program); [ -n "$P" ] && [ "$P" != "$OLD" ] && grep -q 'shown 1' /tmp/frontend_state 2>/dev/null && return 0; done; return 1; }
off() { while grep -q " $INI " /proc/mounts; do umount $INI || break; done; while grep -q " $OPT " /proc/mounts; do umount $OPT || break; done; }
back() { trap - EXIT HUP INT TERM; off; load; sleep 1
	[ "$(md5sum < $INI)" = "$WAS" ] && [ "$(md5sum < $OPT)" = "$WASO" ] && echo "ini and options as they were" || { echo "FAIL ini or options differ"; BAD=1; }
	[ "$(cut -d. -f1 /proc/uptime)" -gt "$UP" ] || { echo "FAIL the MiSTer restarted"; BAD=1; }
	rm -rf $T; echo "$BAD failures"; [ $BAD = 0 ]; exit; }
trap back EXIT HUP INT TERM
cp $INI $T/ini.was; cp $OPT $T/opt.was
for M in "$@"; do
	off
	sed "s/^video_mode=.*/video_mode=$M/" $T/ini.was > $T/ini; { grep -v '^menu_size=' $T/opt.was; echo "menu_size=$SMALL"; } > $T/opt
	mount --bind $T/ini $INI; mount --bind $T/opt $OPT
	load || { echo "FAIL $M: the menu did not open"; BAD=1; continue; }
	sleep 2.5
	python3 - "$D/m$(echo $M | tr , _)s$SMALL" "$M" <<'P' || BAD=1
import fcntl, mmap, os, re, struct, sys, time
name, mode = sys.argv[1:]
w, h = map(int, open("/sys/class/graphics/fb0/virtual_size").read().split(","))
pad = os.open("/dev/uinput", os.O_WRONLY | os.O_NONBLOCK)
fcntl.ioctl(pad, 0x40045564, 1)
for k in range(1, 120): fcntl.ioctl(pad, 0x40045565, k)
os.write(pad, struct.pack("80sHHHHi", b"test keys", 3, 0x1209, 0x7777, 1, 0) + bytes(4 * 64 * 4)); fcntl.ioctl(pad, 0x5501); time.sleep(1.2)
fb = mmap.mmap(os.open("/dev/mem", os.O_RDONLY | os.O_SYNC), w * h * 2, mmap.MAP_SHARED, mmap.PROT_READ, offset=0x22000000 + (w * h * 2 & ~4095))
def page(): return fb[:]
ROWS = range(h * 27 // 100, h * 5 // 6, h // 36)  # below the tabs in each of the sizes
def some(): return [fb[y * w * 2:(y + 1) * w * 2] for y in ROWS]  # quick
grown = []
def key(k):  # tabs, up and down only: nothing starts
    was = some(); t = time.time()
    for v in 1, 0: os.write(pad, struct.pack("llHHi", 0, 0, 1, k, v) + struct.pack("llHHi", 0, 0, 0, 0, 0)); time.sleep(.03)
    last = t; first = 0; chain = None; worst = 0
    while time.time() - t < 1.5:
        now = some()
        if now != was:
            top = min(i for i in range(len(ROWS)) if now[i] != was[i]); was = now; at = last; last = time.time(); first = first or last
            # a picture that grows: change after change, each one further down
            if chain and top > chain[1] and last - at < .12: chain = (chain[0], top); worst = max(worst, last - chain[0])
            else: chain = (last, top)
    grown.append(worst * 1000)
    return (first - t) * 1000, (last - t) * 1000
o = []; ok = True
for n, k in enumerate((None, 13, 108, 108, 13)):
    if k: a, b = key(k); o.append("%d/%d" % (a, b)); ok = ok and 0 < a <= (300 if k == 13 else 100)  # another tab is shown when all of it is there; its light piece answers at once, see tabs_test.py
    d = page()
    open("%s_%d_%dx%d.raw" % (name, n, w, h), "wb").write(d)
    if len(set(struct.unpack("<%dH" % (w * h), d))) < 20: print("FAIL", mode, "empty picture"); sys.exit(1)
ok = ok and max(grown) <= 50  # three pictures of the TV: looking takes a part of one
print("ok  " if ok else "FAIL", "video_mode", mode, "page %dx%d" % (w, h), "answer/all there, ms:", " ".join(o), " growing from the top, ms:", " ".join("%d" % g for g in grown))
sys.exit(0 if ok else 1)
P
	[ -z "$TABS" ] || { python3 $(dirname $0)/tabs_test.py $TABS 1 | if [ -n "$SHOW" ]; then cat; else grep -v "^ok" || true; fi; } | tee $T/tabs; [ -z "$TABS" ] || grep -qx "0 failures" $T/tabs || BAD=1 # TABS=4: how evenly the tabs slide, too
done
