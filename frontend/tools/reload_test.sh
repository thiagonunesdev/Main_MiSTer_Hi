#!/bin/sh
# On the MiSTer, main menu open: sh reload_test.sh <times>
# Loads the menu again and again. The MiSTer must not restart, no controller may be lost, and the
# program has to have all of them open again within 3 seconds.
[ "$(cat /tmp/CORENAME)" = MENU ] || { echo "not in the main menu"; exit 1; }
program() { pidof MiSTer_Frontend | cut -d' ' -f1; }
pads() { ls /sys/class/input | grep -c '^js'; }
lost() { dmesg | grep -c 'USB disconnect'; }
open() { ls -l /proc/$(program)/fd 2>/dev/null | grep -c '/dev/input/event'; }
UP=$(cut -d. -f1 /proc/uptime); PADS=$(pads); LOST=$(lost); OPEN=$(open); BAD=0
echo "$PADS controllers, $OPEN inputs open"
for i in $(seq "${1:-5}"); do
	OLD=$(program); echo 'load_core menu.rbf' > /dev/MiSTer_cmd; T=0
	while [ $T -lt 30 ]; do sleep .1; T=$((T + 1)); P=$(program); [ -n "$P" ] && [ "$P" != "$OLD" ] && [ "$(open)" -ge "$OPEN" ] && break; done
	R=ok; [ $T -lt 30 ] && [ "$(pads)" = "$PADS" ] && [ "$(lost)" = "$LOST" ] || { R=FAIL; BAD=$((BAD + 1)); }
	echo "$R   inputs open after $((T * 100)) ms, $(pads) controllers, $(($(lost) - LOST)) lost"
	sleep 4
done
[ "$(cut -d. -f1 /proc/uptime)" -gt "$UP" ] || { echo "FAIL the MiSTer restarted"; BAD=$((BAD + 1)); }
echo "$BAD failures"; [ $BAD = 0 ]
