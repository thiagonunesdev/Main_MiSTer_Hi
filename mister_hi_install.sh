#!/bin/bash
# Installs or updates the MiSTer Hi. Run it from the Scripts menu or over SSH.
# The official MiSTer program is not changed. mister_hi_uninstall.sh takes everything back.
set -u
FAT=${FAT:-/media/fat}
URL=${URL:-https://raw.githubusercontent.com/thiagonunesdev/Main_MiSTer_Hi/db}
ID=thiagonunesdev/Main_MiSTer_Hi
NEW=$FAT/frontend/.new
INI=$FAT/MiSTer.ini

fail() { echo; echo "ERROR: $1"; echo "Nothing was changed."; rm -rf "$NEW"; exit 1; }

CERT=()
for PEM in "$FAT/Scripts/.config/downloader/cacert.pem" /etc/ssl/certs/cacert.pem; do # the Downloader keeps a newer one
	[ -s "$PEM" ] && { CERT=(--cacert "$PEM"); break; }
done
get() { curl -fsSL "${CERT[@]}" --retry 3 --connect-timeout 20 -o "$2" "$URL/$1"; }

[ -d "$FAT" ] || { echo "ERROR: $FAT not found. Run this on the MiSTer."; exit 1; }
echo "MiSTer Hi: install or update"
echo
FREE=$(df -Pk "$FAT" | awk 'END { print $4 }')
[ "${FREE:-0}" -gt 51200 ] || { echo "ERROR: 50 MB of free space are needed."; exit 1; }

# Everything is downloaded and checked before the first change
rm -rf "$NEW"; mkdir -p "$NEW" || fail "cannot write to the card"
get files/frontend/files.txt "$NEW/files.txt" || fail "download failed. Check the network and the date of the MiSTer, or run update_all once"
grep -q "  frontend/MiSTer_Frontend$" "$NEW/files.txt" || fail "the list of files is damaged"
ALL=$(grep -c . "$NEW/files.txt"); N=0; TODO=()
while read -r MD5 FILE; do
	N=$((N + 1))
	case $FILE in frontend/*|Scripts/mister_hi_*) ;; *) fail "unexpected file $FILE" ;; esac
	case $FILE in *..*) fail "unexpected file $FILE" ;; esac
	if [ "$(md5sum "$FAT/$FILE" 2>/dev/null | cut -d' ' -f1)" = "$MD5" ]; then continue; fi
	printf '\r%d of %d  %-44s' $N $ALL "${FILE##*/}"
	mkdir -p "$NEW/$(dirname "$FILE")"
	get "files/$FILE" "$NEW/$FILE" </dev/null || fail "download of $FILE failed"
	[ "$(md5sum "$NEW/$FILE" | cut -d' ' -f1)" = "$MD5" ] || fail "$FILE is damaged, try again in a few minutes"
	TODO+=("$FILE")
done < "$NEW/files.txt"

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

for FILE in ${TODO[@]+"${TODO[@]}"}; do
	mkdir -p "$FAT/$(dirname "$FILE")"
	mv -f "$NEW/$FILE" "$FAT/$FILE" || { echo; echo "ERROR: cannot write $FILE. Run the installer again."; exit 1; }
done
mv -f "$NEW/files.txt" "$FAT/frontend/files.txt"
chmod +x "$FAT/frontend/MiSTer_Frontend" "$FAT"/Scripts/mister_hi_*.sh 2>/dev/null
if ! cmp -s "$NEW/MiSTer.ini" "$INI"; then
	sync # the program is complete before the MiSTer is told to start it
	mv -f "$NEW/MiSTer.ini" "$INI" || { echo; echo "ERROR: cannot change MiSTer.ini. The official menu stays."; exit 1; }
fi
# Later updates come with the Downloader and update_all
grep -qsF "[$ID]" "$FAT/downloader.ini" ||
	printf '[%s]\ndb_url = %s/db.json\n' "$ID" "$URL" > "$FAT/downloader_mister_hi.ini"
rm -f "$FAT/Scripts/mister_hi_install.sh" # its first name
rm -rf "$NEW"; sync

echo; echo
echo "Installed: ${#TODO[@]} new files, $((ALL - ${#TODO[@]})) were already there."
echo "Turn the MiSTer off and on to start it."
