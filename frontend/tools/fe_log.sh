#!/bin/bash
# Black box: what the system was doing up to the moment it froze.
# Started at boot by /media/fat/linux/user-startup.sh. The card is mounted "sync", so every line
# is safe once written. If the lines stop, the whole machine froze; if they go on while the
# MiSTer cannot be reached, only the network did.
DIR=/media/fat/frontend/logs
LOG=$DIR/system.txt
MAX=1000000
EVERY=5

case "$2$1" in *stop*) kill $(cat /tmp/fe_log.pid 2>/dev/null) 2>/dev/null; exit 0;; esac
if [ "$1" != run ]; then
	[ -e /tmp/fe_log.pid ] && kill -0 $(cat /tmp/fe_log.pid) 2>/dev/null && exit 0
	setsid nice -n 19 taskset 1 "$0" run >/dev/null 2>&1 </dev/null &
	exit 0
fi

echo $$ > /tmp/fe_log.pid
mkdir -p $DIR
rotate() { [ "$(stat -c %s $LOG 2>/dev/null || echo 0)" -gt $MAX ] && mv -f $LOG $DIR/system_old.txt; }
rotate
{ echo; echo "===== power on, build $(sha256sum /media/fat/frontend/MiSTer_Frontend | cut -c1-12)"; dmesg; } >> $LOG
( while true; do dmesg -W | while IFS= read -r l; do echo "K $l" >> $LOG; done; sleep 5; done ) &
KERNEL=$!
trap 'pkill -P $KERNEL; kill $KERNEL; rm -f /tmp/fe_log.pid; exit 0' TERM INT

n=0; before=
while true; do
	read -r up _ < /proc/uptime
	core=; read -r core < /tmp/CORENAME 2>/dev/null || true
	state=; read -r state < /tmp/frontend_state 2>/dev/null || true
	read -r load _ < /proc/loadavg
	while read -r k v _; do [ "$k" = MemAvailable: ] && mem=$v; done < /proc/meminfo
	net=; read -r net < /sys/class/net/wlan0/operstate 2>/dev/null || true
	pid=$(pidof MiSTer_Frontend MiSTer); pid=${pid%% *}
	threads=; for t in /proc/$pid/task/*/stat; do read -r l < $t 2>/dev/null && l=${l##*) } && set -- $l && threads+="$1${12}/${13} "; done
	printf -v now '%(%H:%M:%S)T' -1
	echo "$now up $up core $core pid $pid [$threads] load $load mem $mem wifi $net | $state" >> $LOG
	n=$((n + 1)); [ $((n % 100)) = 0 ] && rotate
	sleep $EVERY
done
