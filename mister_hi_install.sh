#!/bin/bash
# Installs or updates the MiSTer Hi. Run it from the Scripts menu or over SSH.
# The official MiSTer program is not changed. mister_hi_uninstall.sh takes everything back.
set -u
FAT=${FAT:-/media/fat}
URL=${URL:-https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db}
ID=thiagonunesdev/Main_MiSTer_Hi
NEW=$FAT/frontend/.new
INI=$FAT/MiSTer.ini

# Not at the very edge: many TVs cut it off
say() { printf '   %s\n' "$@"; }
# One line for each update, in case something goes wrong with one of them. Stays on the card, the last 40 lines
note() {
	{ tail -n 39 "$FAT/frontend/updates.txt" 2>/dev/null; echo "restart $(date +%Y-%m-%d_%H:%M:%S) $*"; } > /tmp/mister_hi_updates && cat /tmp/mister_hi_updates > "$FAT/frontend/updates.txt"
}
version_of() { grep -ao "MiSTer Hi 1\.0-[a-z0-9.]*" "$1" 2>/dev/null | head -n 1 | cut -c11-; }
# In 10 seconds, or at once with any key. Stays here until the MiSTer goes down: a script that ends
# gives the screen back to the menu
restart() {
	while read -rsn1 -t 0.05; do :; done # keys pressed before
	for LEFT in 10 9 8 7 6 5 4 3 2 1; do
		printf '\r   Restarting in %2d seconds. Press any key to restart now.  ' $LEFT
		read -rsn1 -t 1; KEY=$?
		[ $KEY = 0 ] && break
		[ $KEY -gt 128 ] || sleep 1 # no keyboard to read from
	done
	printf '\r   %-60s\n' "Restarting..."
	# As the MiSTer itself does it: the core stops first. It draws the screen from the memory all the
	# time, and a restart in the middle of that can leave the picture broken until the next one
	PIDS=$(pidof MiSTer MiSTer_Frontend); GPO=$(devmem 0xFF706010 32 2>/dev/null)
	note "from ${WAS:-none} to $(version_of "$FAT/frontend/MiSTer_Frontend") by $([ $KEY = 0 ] && echo key || echo time) at $LEFT up $(cut -d. -f1 /proc/uptime) gpo ${GPO:-none}"
	sync
	case $GPO in 0x*)
		kill -STOP $PIDS 2>/dev/null
		devmem 0xFF706010 32 $((GPO & 0x3FFFFFFF | 0x40000000)) 2>/dev/null
		sleep 0.5
	esac
	reboot
	sleep 60
	# Still here: everything goes on as before
	case $GPO in 0x*) devmem 0xFF706010 32 $((GPO)) 2>/dev/null; kill -CONT $PIDS 2>/dev/null; esac
}

# What was downloaded goes away, and the folder too when it was not there before
clean() { rm -rf "$NEW"; rmdir "$FAT/frontend" 2>/dev/null; sync; }
fail() { echo; say "ERROR: $1"; say "Nothing was changed."; clean; exit 1; }
trap 'trap "" INT TERM HUP; echo; echo; say "Cancelled. Nothing was changed."; clean; exit 1' INT TERM HUP

CERT=()
for PEM in "$FAT/Scripts/.config/downloader/cacert.pem" /etc/ssl/certs/cacert.pem; do # the Downloader keeps a newer one
	[ -s "$PEM" ] && { CERT=(--cacert "$PEM"); break; }
done
export RES_OPTIONS="timeout:1 attempts:5" # a name server that does not answer costs one second, not five
get() { curl -fsSL "${CERT[@]}" --retry 3 --connect-timeout 20 -o "$2" "$URL/$1"; }

[ -d "$FAT" ] || { say "ERROR: $FAT not found. Run this on the MiSTer."; exit 1; }
say "MiSTer Hi: install or update"
say "Ctrl+C cancels while it downloads."
echo
FREE=$(df -Pk "$FAT" | awk 'END { print $4 }')
[ "${FREE:-0}" -gt 51200 ] || { say "ERROR: 50 MB of free space are needed."; exit 1; }

printf '   Looking for what is new...'
# Everything is downloaded and checked before the first change
rm -rf "$NEW"; mkdir -p "$NEW" || fail "cannot write to the card"
# Just turned on: Wi-Fi may need half a minute to be there. 6, 7: no name server yet, or no way to it
online() {
	local END=$((SECONDS + ${WAIT:-45})) R SAID=
	while :; do
		get files/frontend/files.txt "$NEW/files.txt" 2>"$NEW/error.txt" && return 0
		R=$?
		case $R in 6|7) ;; *) break ;; esac
		[ $SECONDS -lt $END ] || break
		[ "$SAID" ] || printf '\r   %-60s' "Waiting for the network..."
		SAID=1; sleep 2
	done
	echo; cat "$NEW/error.txt"
	return $R
}
online || fail "download failed. Check the network and the date of the MiSTer, or run update_all once"
grep -q "  frontend/MiSTer_Frontend$" "$NEW/files.txt" || fail "the list of files is damaged"
ALL=$(grep -c . "$NEW/files.txt"); N=0; TODO=()
while read -r MD5 FILE; do
	N=$((N + 1))
	case $FILE in frontend/*|Scripts/mister_hi_*) ;; *) fail "unexpected file $FILE" ;; esac
	case $FILE in *..*) fail "unexpected file $FILE" ;; esac
	if [ "$(md5sum "$FAT/$FILE" 2>/dev/null | cut -d' ' -f1)" = "$MD5" ]; then continue; fi
	mkdir -p "$NEW/$(dirname "$FILE")"
	printf 'url = "%s/files/%s"\noutput = "%s/%s"\n' "$URL" "$FILE" "$NEW" "$FILE" >> "$NEW/get.txt"
	TODO+=("$FILE")
done < "$NEW/files.txt"

# All in one go: one connection for all of them, the address is asked for only once
if [ ${#TODO[@]} -gt 0 ]; then
	N=0; printf '\r   0 of %d  %-44s' ${#TODO[@]} "Downloading..."
	# The names come through stderr: curl keeps what goes to a pipe until it has 4 KB of it
	curl -fsSL "${CERT[@]}" --fail-early --retry 3 --connect-timeout 20 -w '%{stderr}%{url_effective}\n' -K "$NEW/get.txt" 2>&1 >/dev/null | while read -r FILE; do
		case $FILE in http*) ;; *) echo; say "$FILE"; continue ;; esac
		N=$((N + 1)); printf '\r   %d of %d  %-44s' $N ${#TODO[@]} "${FILE##*/}"
	done
	[ "${PIPESTATUS[0]}" = 0 ] || fail "download failed, try again in a few minutes"
	printf '\r   %-60s' "Checking and installing..."
	while read -r MD5 FILE; do
		[ -e "$NEW/$FILE" ] || continue
		[ "$(md5sum "$NEW/$FILE" | cut -d' ' -f1)" = "$MD5" ] || fail "$FILE is damaged, try again in a few minutes"
	done < "$NEW/files.txt"
	for FILE in "${TODO[@]}"; do [ -e "$NEW/$FILE" ] || fail "$FILE is missing, try again in a few minutes"; done
fi

# main= in the [MiSTer] section. Another main= stays as a comment, for the uninstaller
if [ -e "$INI" ]; then SRC=$INI; else SRC=/dev/null; fi
awk '
	function put() { print "main=frontend/MiSTer_Frontend" cr; done = 1 }
	{
		line = $0; cr = sub(/\r$/, "", line) ? "\r" : ""
		low = tolower(line); sub(/^\357\273\277/, "", low)
	}
	low ~ /^[ \t]*\[/ {
		in_main = low ~ /^[ \t]*\[mister\]/
		print
		if (in_main && !done) put()
		next
	}
	in_main && low ~ /^[ \t]*main[ \t]*=[ \t]*frontend\/mister_frontend[ \t]*(;.*)?$/ { next }
	in_main && low ~ /^[ \t]*main[ \t]*=/ { print ";before_mister_hi " $0; next }
	{ print }
	END { if (!done) { cr = ""; if (NR) print ""; print "[MiSTer]"; put() } }
' "$SRC" > "$NEW/MiSTer.ini" || fail "cannot prepare MiSTer.ini"
[ "$(grep -c '^main=frontend/MiSTer_Frontend' "$NEW/MiSTer.ini")" = 1 ] || fail "cannot prepare MiSTer.ini"

# Nothing of it may be missing: every line of the old one, and what was written is what is on the card
OLD=$(grep -c '' "$SRC"); [ "$(grep -c '' "$NEW/MiSTer.ini")" -ge "${OLD:-0}" ] || fail "cannot prepare MiSTer.ini"
if [ -e "$INI" ] && [ ! -e "$FAT/MiSTer.ini.before_mister_hi" ] && ! cmp -s "$NEW/MiSTer.ini" "$INI"; then
	cp "$INI" "$NEW/before" && cmp -s "$INI" "$NEW/before" || fail "cannot keep a copy of MiSTer.ini. Is the card full?"
	mv -f "$NEW/before" "$FAT/MiSTer.ini.before_mister_hi" || fail "cannot keep a copy of MiSTer.ini"
fi
sync

WAS=$(version_of "$FAT/frontend/MiSTer_Frontend")
trap '' INT TERM HUP # from here on it takes a few seconds, and is not left half done
for FILE in ${TODO[@]+"${TODO[@]}"}; do
	mkdir -p "$FAT/$(dirname "$FILE")"
	mv -f "$NEW/$FILE" "$FAT/$FILE" || { echo; say "ERROR: cannot write $FILE. Run the installer again."; exit 1; }
done
mv -f "$NEW/files.txt" "$FAT/frontend/files.txt"
chmod +x "$FAT/frontend/MiSTer_Frontend" "$FAT"/Scripts/mister_hi_*.sh 2>/dev/null
if ! cmp -s "$NEW/MiSTer.ini" "$INI"; then
	sync # the program is complete before the MiSTer is told to start it
	mv -f "$NEW/MiSTer.ini" "$INI" || { echo; say "ERROR: cannot change MiSTer.ini. The official menu stays."; exit 1; }
	INI_NEW=1
fi
# Later updates come with the Downloader and update_all
grep -qsF "[$ID]" "$FAT/downloader.ini" ||
	printf '[%s]\ndb_url = %s/db.json\n' "$ID" "$URL" > "$FAT/downloader_mister_hi.ini"
rm -f "$FAT/Scripts/mister_hi_install.sh" # its first name
rm -rf "$NEW"; sync

echo; echo
say "Installed: ${#TODO[@]} new files, $((ALL - ${#TODO[@]})) were already there."
[ ${#TODO[@]} -gt 0 ] || [ -n "${INI_NEW:-}" ] || { say "Everything is up to date."; exit 0; }
CORE=$(cat /tmp/CORENAME 2>/dev/null)
if [ -n "${TEST:-}" ] || [ "$CORE" != MENU ]; then # never while a game is running
	say "Turn the MiSTer off and on to start it."
	exit 0
fi
say "The MiSTer Hi opens after the restart."
restart
