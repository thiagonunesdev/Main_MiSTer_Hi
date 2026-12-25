#!/bin/bash
# Removes the MiSTer Hi and goes back to the official menu.
# Asks whether the downloaded covers, and the collections and play times, go too. Favorites,
# screenshots, saves and the covers of the user are never touched.
set -u
FAT=${FAT:-/media/fat}
INI=$FAT/MiSTer.ini
DIR=$FAT/frontend
ID=thiagonunesdev/Main_MiSTer_Hi

# Not at the very edge: many TVs cut it off
say() { printf '   %s\n' "$@"; }
# In 10 seconds, or at once with any key. Stays here until the MiSTer goes down: a script that ends
# gives the screen back to the menu
restart() {
	trap '' INT
	while read -rsn1 -t 0.05; do :; done # keys pressed before
	for LEFT in 10 9 8 7 6 5 4 3 2 1; do
		printf '\r   Restarting in %2d seconds. Press any key to restart now.  ' $LEFT
		read -rsn1 -t 1; KEY=$?
		[ $KEY = 0 ] && break
		[ $KEY -gt 128 ] || sleep 1 # no keyboard to read from
	done
	printf '\r   %-60s\n' "Restarting..."
	sync
	# As the MiSTer itself does it: the core stops first. It draws the screen from the memory all the
	# time, and a restart in the middle of that can leave the picture broken until the next one
	PIDS=$(pidof MiSTer MiSTer_Frontend); GPO=$(devmem 0xFF706010 32 2>/dev/null)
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

CORE=$(cat /tmp/CORENAME 2>/dev/null)
if [ -z "${TEST:-}" ] && [ -n "$CORE" ] && [ "$CORE" != MENU ]; then
	say "A game is running. Go back to the main menu and start this script again."
	exit 1
fi

# yes or no; no without an answer
ask() {
	[ -n "${TEST:-}" ] && { [ "$2" = yes ]; return; }
	dialog --title "MiSTer Hi" --defaultno --yesno "$1" 10 60
}
LOG=$DIR/covers_downloaded.txt
COVERS= DATA=
if [ -s "$LOG" ]; then
	MB=$(awk '{ n += $1 } END { print int(n / 1048576 + 1) }' "$LOG")
	ask "Delete the $(grep -c . "$LOG") pictures of games that were downloaded ($MB MB)?\n\nThose you have added yourself stay.\n\nApagar as imagens baixadas? As suas continuam." "${DEL_COVERS:-no}" && COVERS=1
fi
if [ -e "$DIR/playtime.txt" ] || [ -d "$DIR/collections" ]; then
	ask "Delete your collections and play times?\n\nThey are of use if you install the MiSTer Hi again.\n\nApagar suas colecoes e tempos de jogo?" "${DEL_DATA:-no}" && DATA=1
fi
[ -z "${TEST:-}" ] && clear

say "Removing the MiSTer Hi"
if [ -e "$INI" ]; then
	awk '
		{ line = $0; sub(/\r$/, "", line); low = tolower(line) }
		low ~ /^[ \t]*main[ \t]*=[ \t]*frontend\/mister_frontend[ \t]*(;.*)?$/ { next }
		{ sub(/^;before_mister_hi /, ""); print }
	' "$INI" > "$INI.new" && { [ -s "$INI.new" ] || [ ! -s "$INI" ]; } &&
		[ "$(grep -c '' "$INI.new")" -ge "$(($(grep -c '' "$INI") - $(grep -ciE '^[[:space:]]*main[[:space:]]*=[[:space:]]*frontend/mister_frontend' "$INI")))" ] && mv -f "$INI.new" "$INI" || {
		say "ERROR: cannot change MiSTer.ini. Nothing was removed."; rm -f "$INI.new"; exit 1; }
fi
rm -f "$FAT/downloader_mister_hi.ini"
# or the next update would bring everything back
if grep -qsF "[$ID]" "$FAT/downloader.ini"; then
	awk -v id="[$ID]" '/^[ \t]*\[/ { off = index($0, id) > 0 } !off' "$FAT/downloader.ini" > "$FAT/downloader.ini.new" && mv -f "$FAT/downloader.ini.new" "$FAT/downloader.ini" || {
		say "Take the section [$ID] out of downloader.ini yourself."; rm -f "$FAT/downloader.ini.new"; }
fi
cmp -s "$INI" "$INI.before_mister_hi" && rm -f "$INI.before_mister_hi"
# What the settings changed in it stays, as the player chose it. The copy goes when it tells nothing new
for OLD in "$FAT"/MiSTer*.ini.before_settings "$FAT"/INI/*.ini.before_settings; do cmp -s "$OLD" "${OLD%.before_settings}" && rm -f "$OLD"; done

if [ -n "$COVERS" ]; then
	while read -r SIZE FILE; do
		case $FILE in ''|*..*|/*) continue ;; esac
		# a cover changed since then belongs to the user
		[ "$(stat -c %s "$FAT/covers/$FILE" 2>/dev/null)" = "$SIZE" ] && rm -f "$FAT/covers/$FILE"
	done < "$LOG"
	cut -d' ' -f2- "$LOG" | sed 's,/[^/]*$,,' | sort -u | while read -r SYSTEM; do rmdir "$FAT/covers/$SYSTEM" 2>/dev/null; done
	rmdir "$FAT/covers/screens" "$FAT/covers" 2>/dev/null
	rm -f "$LOG"
fi
[ -n "$DATA" ] && { rm -f "$DIR/playtime.txt" "$DIR"/collections/*.txt; rmdir "$DIR/collections" 2>/dev/null; }

# Only what was installed: a file changed by the user stays
if [ -e "$DIR/files.txt" ]; then
	while read -r MD5 FILE; do
		case $FILE in frontend/*) ;; *) continue ;; esac
		[ "$(md5sum "$FAT/$FILE" 2>/dev/null | cut -d' ' -f1)" = "$MD5" ] && rm -f "$FAT/$FILE"
	done < "$DIR/files.txt"
fi
rm -f "$DIR"/MiSTer_Frontend* "$DIR"/*.new "$DIR/tint.bin" "$DIR/files.txt" "$DIR/updates.txt" "$DIR/library.txt" "$DIR/day_seen.txt" "$DIR/last.txt" "$DIR/recent.txt" "$DIR/news.txt" "$DIR/arcade.txt" "$DIR/options.txt" "$DIR/crash.txt" "$DIR/disabled"
rm -f "$DIR/core_colour.dat" "$DIR/licences.txt"
rm -f "$DIR/community/community" "$DIR/community/login" "$DIR"/community/result* "$DIR"/community/refused.* "$DIR/community/won" "$DIR/community/week" "$DIR"/community/*.week "$DIR"/community/*.new; rmdir "$DIR/community" 2>/dev/null
# The diagnostic log, where it was set up: its two lines in the startup file, the others stay
UP=$FAT/linux/user-startup.sh
if grep -qs 'frontend/fe_log\.sh' "$UP"; then
	awk '/frontend\/fe_log\.sh/ || /^# MiSTer Frontend log/ { next } { print }' "$UP" > "$UP.new" &&
		[ "$(grep -c '' "$UP.new")" -ge "$(($(grep -c '' "$UP") - 2))" ] && cat "$UP.new" > "$UP" # keeps its permissions
	rm -f "$UP.new"
fi
rm -f "$DIR/fe_log.sh" "$DIR"/logs/system*.txt; rmdir "$DIR/logs" 2>/dev/null
rm -f "$DIR/info/day_more.txt" "$DIR"/stories/*.txt "$DIR"/art/*/*.jpg
rmdir "$DIR"/art/* "$DIR/art" 2>/dev/null
rmdir "$DIR/stories" "$DIR/info" "$DIR/systems" "$DIR" 2>/dev/null
rm -f "$FAT/Scripts/mister_hi_install_update.sh" "$FAT/Scripts/mister_hi_install.sh" "$FAT/Scripts/mister_hi_uninstall.sh"
sync

say "Done. The official menu is back."
[ -n "${TEST:-}" ] && exit 0
restart
