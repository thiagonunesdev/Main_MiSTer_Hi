#!/bin/bash
# Removes the MiSTer Hi and goes back to the official menu.
# Favorites, collections, play time, covers, screenshots and saves stay on the card.
set -u
FAT=${FAT:-/media/fat}
INI=$FAT/MiSTer.ini
DIR=$FAT/frontend

CORE=$(cat /tmp/CORENAME 2>/dev/null)
if [ -z "${TEST:-}" ] && [ -n "$CORE" ] && [ "$CORE" != MENU ]; then
	echo "A game is running. Go back to the main menu and start this script again."
	exit 1
fi

echo "Removing the MiSTer Hi"
if [ -e "$INI" ]; then
	awk '
		{ line = $0; sub(/\r$/, "", line); low = tolower(line) }
		low ~ /^[ \t]*main[ \t]*=[ \t]*frontend\/mister_frontend[ \t]*(;.*)?$/ { next }
		{ sub(/^;before_mister_hi /, ""); print }
	' "$INI" > "$INI.new" && { [ -s "$INI.new" ] || [ ! -s "$INI" ]; } && mv -f "$INI.new" "$INI" || {
		echo "ERROR: cannot change MiSTer.ini. Nothing was removed."; rm -f "$INI.new"; exit 1; }
fi
rm -f "$FAT/downloader_mister_hi.ini"

# Only what was installed: a file changed by the user stays
if [ -e "$DIR/files.txt" ]; then
	while read -r MD5 FILE; do
		case $FILE in frontend/*) ;; *) continue ;; esac
		[ "$(md5sum "$FAT/$FILE" 2>/dev/null | cut -d' ' -f1)" = "$MD5" ] && rm -f "$FAT/$FILE"
	done < "$DIR/files.txt"
fi
rm -f "$DIR"/MiSTer_Frontend* "$DIR/files.txt" "$DIR/library.txt" "$DIR/last.txt" "$DIR/arcade.txt" "$DIR/covers_checked.txt" "$DIR/crash.txt" "$DIR/disabled"
rmdir "$DIR/info" "$DIR/systems" "$DIR" 2>/dev/null
rm -f "$FAT/Scripts/mister_hi_install.sh" "$FAT/Scripts/mister_hi_uninstall.sh"
sync

echo "Done. The official menu is back."
[ -n "${TEST:-}" ] && exit 0
echo "The MiSTer restarts in 10 seconds."
sleep 10
reboot
