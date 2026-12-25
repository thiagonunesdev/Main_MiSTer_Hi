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
version_of() { LC_ALL=C grep -m 1 -ao "MiSTer Hi 1\.0-[a-z0-9.]*" "$1" 2>/dev/null | head -n 1 | cut -c11-; }
# LETTERS: made by frontend/tools/make_installer_art.cpp, the logo and a font for each size of a letter
art() { case $1 in
16x32) cat <<'END'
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
END
;;
16x24) cat <<'END'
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
iP8HKsj+ORFmAAA=
END
;;
12x24) cat <<'END'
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
END
;;
16x16) cat <<'END'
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
lwtHAAA=
END
;;
8x16) cat <<'END'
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
END
;;
8x8) cat <<'END'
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
q7xIq1h8H/wbnn1pYPMWAAA=
END
;;
esac; }
# END OF LETTERS

# ---- The screen. On the TV: the logo, the steps and a bar, in large letters. Over SSH, or where that is not
# possible, the plain lines. The letters and the colours of the text screen are put back at the end: others use it too
MEM=${MEM:-/tmp} UI= PT= FONT_OLD=$MEM/mister_hi_font_before
grep -qs '^language=pt' "$FAT/frontend/options.txt" && PT=1
t() { if [ "$PT" ]; then T=$2; else T=$1; fi; } # English, Portuguese
wide() { local LC_ALL=C; local X=${1//[$'\x80'-$'\xbf']/}; WIDE=${#X}; }
at() { printf '\e[%d;%dH' $((Y0 + $1)) $((X0 + $2)); }
# a piece of the font by its number, in G: make_installer_art.cpp. No other program is started for it, that takes time
g() { local X; G=; for X in "$@"; do X=$((0x$X)); printf -v X '\\xef\\x%x\\x%x' $((128 + (X >> 6))) $((128 + (X & 63))); printf -v X "$X"; G+=$X; done; }
# 0 behind it all, 1 box, 2 pink, 3 yellow, 4 white, 5 grey, 6 green, 7 the row it is at
ink() { printf '\e[3%d;4%dm' $1 $2; }
many() { local X; printf -v X '%*s' $1 ''; printf '%s' "${X// /"$2"}"; }
row() { at $1 1; ink 4 ${2:-1}; printf '%76s' ''; }
right() { wide "$2"; at $1 $((74 - WIDE)); printf '%s' "$2"; }
middle() { wide "$2"; at $1 0; ink 5 0; printf '%78s' ''; at $1 $(((78 - WIDE) / 2)); printf '%s' "$2"; }
title() { at 11 1; ink 0 2; printf '%76s' ''; at 11 3; printf '%s' "$1"; right 11 "$2"; }
step() { # which, how: 0 still to come, 1 done, 2 at it; what stands on the right
	local B=1 C=5; [ $2 = 2 ] && B=7 C=4; [ $2 = 1 ] && C=2
	row $((14 + $1)); at $((14 + $1)) 2; ink 4 $B; printf '%74s' ''; at $((14 + $1)) 4
	case $2 in 0) ink 5 $B; printf '%s ' "$DOT" ;; 1) ink 6 $B; printf '%s' "$TICK" ;; 2) ink 3 $B; printf '%s' "$ARROW" ;; esac
	at $((14 + $1)) 7; ink $C $B; printf '%s' "${STEP[$1]}"
	[ $2 = 2 ] && ink 3 $B || ink 5 $B; right $((14 + $1)) "${3:-}"
}
bar() { # rows, of 1000, colour, first row
	local F=$(($2 * 70 / 1000)); [ $F -gt 70 ] && F=70
	local K; for ((K = 0; K < $1; K++)); do
		local P=$BAR1; [ $1 = 2 ] && { [ $K = 0 ] && P=$BAR_A || P=$BAR_B; }
		at $(($4 + K)) 4; ink $3 1; many $F "$P"; ink 7 1; many $((70 - F)) "$P"
	done
}
big() { # a word in letters of two rows
	local K I Q R ALL='PRONTDE!UMIACLS'
	for R in 0 2; do
		at $((20 + R / 2)) 4; ink $2 1
		for ((K = 0; K < ${#1}; K++)); do
			Q=${ALL%%"${1:K:1}"*}; [ "$Q" = "$ALL" ] && { printf '  '; continue; }
			I=$((128 + ${#Q} * 4 + R)); printf -v Q '%x %x' $I $((I + 1)); g $Q; printf '%s' "$G"
		done
	done
}
ui_off() {
	[ "$UI" ] || return 0
	UI=; [ "${SCREEN:-}" ] || setfont "$FONT_OLD" 2>/dev/null
	printf '\e]R\e[0m\e[?25h\e[2J\e[H'
}
ui_on() {
	local W H CW CH SIZE= L
	if [ "${SCREEN:-}" ]; then W=${SCREEN%x*} H=${SCREEN#*x} # to try it without a TV
	else
		case $(tty) in /dev/tty[0-9]*) ;; *) return ;; esac
		IFS=, read -r W H < /sys/class/graphics/fb0/virtual_size || return
	fi 2>/dev/null
	for L in 16x32 16x24 12x24 16x16 8x16 8x8; do
		CW=${L%x*} CH=${L#*x}
		[ $((W / CW)) -ge 80 ] && [ $((H / CH)) -ge 30 ] && { SIZE=$L; break; }
	done
	[ "$SIZE" ] && art $SIZE | base64 -d 2>/dev/null | gzip -dc > $MEM/mister_hi_art 2>/dev/null || return
	tail -n +11 $MEM/mister_hi_art > $MEM/mister_hi_font
	[ "${SCREEN:-}" ] || { setfont -O "$FONT_OLD" 2>/dev/null && [ -s "$FONT_OLD" ] && setfont $MEM/mister_hi_font 2>/dev/null; } || { [ -s "$FONT_OLD" ] && setfont "$FONT_OLD" 2>/dev/null; return; }
	UI=1; COLS=$((W / CW)) ROWS=$((H / CH)); Y0=$(((ROWS - 28) / 2 + 1)) X0=$(((COLS - 78) / 2 + 1))
	trap ui_off EXIT
	printf '\e%%G\e[?25l\e]P0%s\e]P1%s\e]P2%s\e]P3%s\e]P4%s\e]P5%s\e]P6%s\e]P7%s' 12060a 24080e e6c6c9 ffd23c ffffff 9a7078 6ce05a 48141e
	ink 4 0; printf '\e[2J'
	g d e; TICK=$G; g f 10; ARROW=$G; g 11; DOT=$G; g a; BAR_A=$G; g b; BAR_B=$G; g c; BAR1=$G
	local K=0; while IFS= read -r L; do LOGO[K]=$L; K=$((K + 1)); [ $K = 10 ] && break; done < $MEM/mister_hi_art
	local M=0; for L in "${LOGO[@]}"; do wide "$L"; [ $WIDE -gt $M ] && M=$WIDE; done
	for K in 0 1 2 3 4 5 6 7 8 9; do at $K $(((78 - M) / 2)); printf '%s' "${LOGO[K]}"; done
	local A B C L_ R_; g 6; A=$G; g 9; B=$G; g 3; C=$G; g 1; L_=$G; g 2; R_=$G
	at 10 0; ink 2 0; g 7; printf %s "$G"; many 76 "$A"; g 8; printf %s "$G"
	for K in 11 12 13 14 15 16 17 18 19 20 21 22 23 24; do [ $K = 12 ] || row $K; ink 2 0; at $K 0; printf %s "$L_"; at $K 77; printf %s "$R_"; done
	at 12 1; ink 2 1; many 76 "$B"; at 25 0; ink 2 0; g 4; printf %s "$G"; many 76 "$C"; g 5; printf %s "$G"
	t "Find the network|Look for what is new|Download|Check|Install" "Encontrar a rede|Procurar o que mudou|Baixar|Conferir|Instalar"; IFS='|' read -r -a STEP <<< "$T"
	for K in 1 2 3 4; do step $K 0; done; step 0 2
	WAS=$(version_of "$FAT/frontend/MiSTer_Frontend")
	if [ "$WAS" ]; then t UPDATING ATUALIZANDO; else t INSTALLING INSTALANDO; fi; title "$T" "$WAS"
	t "Ctrl+C: cancel. Nothing changes until the download is complete." "Ctrl+C: cancelar. Nada muda até terminar de baixar."; middle 27 "$T"
	t "The official MiSTer program is not changed." "O programa oficial do MiSTer não é alterado."; [ $ROWS -lt 32 ] || middle 28 "$T"
	bar 2 0 3 20
}
# How it ended: a word, its colour, what there is to say. Then a key, as after any script
ui_end() {
	local K; for K in 20 21 22 23 24; do row $K; done; big "$1" $2
	K=22
	ink 4 1; local W X=; for W in $3; do wide "$X $W"; if [ $WIDE -gt 70 ]; then at $K 4; printf '%s' "$X"; K=$((K + 1)); X=$W; else X=${X:+$X }$W; fi; done; at $K 4; printf '%s' "$X"
	[ "${4:-}" ] && { at $((K + 1)) 4; ink 5 1; printf '%s' "$4"; }
	t "Any key: back" "Qualquer tecla: voltar"; middle 27 "$T"
	while read -rsn1 -t 0.05; do :; done; [ -n "${TEST:-}" ] || read -rsn1
	ui_off
}

# In 10 seconds, or at once with any key. Stays here until the MiSTer goes down: a script that ends
# gives the screen back to the menu
restart() {
	while read -rsn1 -t 0.05; do :; done # keys pressed before
	for LEFT in 10 9 8 7 6 5 4 3 2 1; do
		if [ "$UI" ]; then t "Restarting in $LEFT" "Reiniciando em $LEFT"; at 21 48; ink 4 1; printf '%22s' ''; right 21 "$T"; bar 1 $((LEFT * 100)) 2 24
		else printf '\r   Restarting in %2d seconds. Press any key to restart now.  ' $LEFT; fi
		read -rsn1 -t 1; KEY=$?
		[ $KEY = 0 ] && break
		[ $KEY -gt 128 ] || sleep 1 # no keyboard to read from
	done
	if [ "$UI" ]; then t "Restarting..." "Reiniciando..."; at 21 48; ink 4 1; printf '%22s' ''; right 21 "$T"; bar 1 0 2 24; middle 27 ""
	else printf '\r   %-60s\n' "Restarting..."; fi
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
fail() { # the same in Portuguese
	stop; clean
	if [ "$UI" ]; then t "ERROR" "ERRO"; local E=$T M; t "$1." "${2:-$1}."; M=$T; t "Nothing was changed." "Nada foi mudado."; ui_end "$E" 3 "${M^}" "$T"; fi
	echo; say "ERROR: $1"; say "Nothing was changed."; exit 1
}
broken() { # after the first change
	if [ "$UI" ]; then t "ERROR" "ERRO"; local E=$T; t "$1." "$2."; ui_end "$E" 3 "${T^}"; fi
	echo; say "ERROR: $1."; exit 1
}
GET=; stop() { [ -z "$GET" ] || kill "$GET" 2>/dev/null; GET=; rm -f $MEM/mister_hi_got; } # a download that goes on beside us
trap 'trap "" INT TERM HUP; stop; ui_off; echo; echo; say "Cancelled. Nothing was changed."; clean; exit 1' INT TERM HUP

CERT=()
for PEM in "$FAT/Scripts/.config/downloader/cacert.pem" /etc/ssl/certs/cacert.pem; do # the Downloader keeps a newer one
	[ -s "$PEM" ] && { CERT=(--cacert "$PEM"); break; }
done
export RES_OPTIONS="timeout:1 attempts:5" # a name server that does not answer costs one second, not five
get() { curl -fsSL "${CERT[@]}" --retry 3 --connect-timeout 20 -o "$2" "$URL/$1"; }

[ -d "$FAT" ] || { say "ERROR: $FAT not found. Run this on the MiSTer."; exit 1; }
ui_on
[ "$UI" ] || { say "MiSTer Hi: install or update"; say "Ctrl+C cancels while it downloads."; echo; }
FREE=$(df -Pk "$FAT" | awk 'END { print $4 }')
[ "${FREE:-0}" -gt 51200 ] || fail "50 MB of free space are needed" "são necessários 50 MB livres no cartão"

[ "$UI" ] || printf '   Looking for what is new...'
# Everything is downloaded and checked before the first change
rm -rf "$NEW"; mkdir -p "$NEW" || fail "cannot write to the card" "não consegui gravar no cartão"
# Just turned on: Wi-Fi may need half a minute to be there. 6, 7: no name server yet, or no way to it
online() {
	local END=$((SECONDS + ${WAIT:-45})) R SAID=
	while :; do
		get files/frontend/files.txt "$NEW/files.txt" 2>"$NEW/error.txt" && return 0
		R=$?
		case $R in 6|7) ;; *) break ;; esac
		[ $SECONDS -lt $END ] || break
		if [ "$UI" ]; then t "waiting" "esperando"; [ "$SAID" ] || step 0 2 "$T"
		else [ "$SAID" ] || printf '\r   %-60s' "Waiting for the network..."; fi
		SAID=1; sleep 2
	done
	[ "$UI" ] || { echo; cat "$NEW/error.txt"; }
	return $R
}
online || fail "download failed. Check the network and the date of the MiSTer, or run update_all once" "não consegui baixar. Confira a rede e a data do MiSTer, ou rode o update_all uma vez"
[ "$UI" ] && { step 0 1; step 1 2; }
grep -q "  frontend/MiSTer_Frontend$" "$NEW/files.txt" || fail "the list of files is damaged" "a lista de arquivos veio estragada"
ALL=$(grep -c . "$NEW/files.txt"); N=0; TODO=()
while read -r MD5 FILE; do
	N=$((N + 1))
	case $FILE in frontend/*|Scripts/mister_hi_*) ;; *) fail "unexpected file $FILE" "arquivo inesperado: $FILE" ;; esac
	case $FILE in *..*) fail "unexpected file $FILE" "arquivo inesperado: $FILE" ;; esac
	if [ "$(md5sum "$FAT/$FILE" 2>/dev/null | cut -d' ' -f1)" = "$MD5" ]; then continue; fi
	mkdir -p "$NEW/$(dirname "$FILE")"
	printf 'url = "%s/files/%s"\noutput = "%s/%s"\n' "$URL" "$FILE" "$NEW" "$FILE" >> "$NEW/get.txt"
	TODO+=("$FILE")
done < "$NEW/files.txt"

# How far it is, for the bar: what is here, of about as much as the files had before. Nobody has said how large the new ones are
about() {
	local F B; WANT=1
	for F in "${TODO[@]}"; do
		B=$(stat -c %s "$FAT/$F" 2>/dev/null) || case $F in */MiSTer_Frontend) B=2600000 ;; */community/community) B=560000 ;; */info/*) B=250000 ;; *.png) B=200000 ;; *) B=20000 ;; esac
		WANT=$((WANT + B))
	done
}
far() {
	local B; [ "$UI" ] || return 0
	B=$(du -sb "$NEW/files" "$NEW/frontend" "$NEW/Scripts" 2>/dev/null | awk '{ s += $1 } END { printf "%d", s }')
	B=$((B / 1000 * 1000 / (WANT / 1000 + 1))); [ $B -gt 990 ] && B=990; [ $B -gt $FAR ] && FAR=$B
	bar 2 $FAR 3 20; printf -v T '%3d%%' $((FAR / 10)); right 23 "$T"
}
# All in one go: one connection for all of them, the address is asked for only once
if [ ${#TODO[@]} -gt 0 ]; then
	if [ "$UI" ]; then t "${#TODO[@]} files" "${#TODO[@]} arquivos"; [ ${#TODO[@]} != 1 ] || T=${T%s}; step 1 1 "$T"; about; FAR=0; t "of" "de"; OF=$T; step 2 2 "0 $OF ${#TODO[@]}"
	else printf '\r   0 of %d  %-44s' ${#TODO[@]} "Downloading..."; fi
	# Each file is told when it is here. In memory, not on the card
	N=0; : > $MEM/mister_hi_got
	curl -fsSL "${CERT[@]}" --fail-early --retry 3 --connect-timeout 20 -w '%{stderr}%{url_effective}\n' -K "$NEW/get.txt" 2>$MEM/mister_hi_got >/dev/null &
	GET=$!; GOING=1
	while [ "$GOING" ]; do
		sleep 0.2; kill -0 "$GET" 2>/dev/null || GOING=
		HAVE=$(grep -c '^\(http\|file\)' $MEM/mister_hi_got)
		if [ "$HAVE" != $N ] || { [ "$UI" ] && [ $N = 0 ]; }; then
			N=$HAVE; NAME=${TODO[$((N < ${#TODO[@]} ? N : N - 1))]##*/}
			if [ "$UI" ]; then step 2 2 "$N $OF ${#TODO[@]}"; row 23; at 23 4; ink 5 1; printf '%-50s' "${NAME:0:50}"
			else printf '\r   %d of %d  %-44s' $N ${#TODO[@]} "${TODO[$((N - 1))]##*/}"; fi
		fi
		[ "$UI" ] && { ink 4 1; far; }
	done
	wait "$GET"; R=$?; GET=
	[ $R = 0 ] || { [ "$UI" ] || { echo; grep -v '^\(http\|file\)' $MEM/mister_hi_got; }; fail "download failed, try again in a few minutes" "não consegui baixar tudo. Tente de novo em alguns minutos"; }
	rm -f $MEM/mister_hi_got
	if [ "$UI" ]; then step 2 1 "${#TODO[@]} $OF ${#TODO[@]}"; step 3 2; bar 2 1000 3 20; row 23; ink 4 1; right 23 "100%"
	else printf '\r   %-60s' "Checking and installing..."; fi
	while read -r MD5 FILE; do
		[ -e "$NEW/$FILE" ] || continue
		[ "$(md5sum "$NEW/$FILE" | cut -d' ' -f1)" = "$MD5" ] || fail "$FILE is damaged, try again in a few minutes" "$FILE veio estragado. Tente de novo em alguns minutos"
	done < "$NEW/files.txt"
	for FILE in "${TODO[@]}"; do [ -e "$NEW/$FILE" ] || fail "$FILE is missing, try again in a few minutes" "faltou $FILE. Tente de novo em alguns minutos"; done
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
' "$SRC" > "$NEW/MiSTer.ini" || fail "cannot prepare MiSTer.ini" "não consegui preparar o MiSTer.ini"
[ "$(grep -c '^main=frontend/MiSTer_Frontend' "$NEW/MiSTer.ini")" = 1 ] || fail "cannot prepare MiSTer.ini" "não consegui preparar o MiSTer.ini"

# Nothing of it may be missing: every line of the old one, and what was written is what is on the card
OLD=$(grep -c '' "$SRC"); [ "$(grep -c '' "$NEW/MiSTer.ini")" -ge "${OLD:-0}" ] || fail "cannot prepare MiSTer.ini" "não consegui preparar o MiSTer.ini"
if [ -e "$INI" ] && [ ! -e "$FAT/MiSTer.ini.before_mister_hi" ] && ! cmp -s "$NEW/MiSTer.ini" "$INI"; then
	cp "$INI" "$NEW/before" && cmp -s "$INI" "$NEW/before" || fail "cannot keep a copy of MiSTer.ini. Is the card full?" "não consegui guardar uma cópia do MiSTer.ini. O cartão está cheio?"
	mv -f "$NEW/before" "$FAT/MiSTer.ini.before_mister_hi" || fail "cannot keep a copy of MiSTer.ini" "não consegui guardar uma cópia do MiSTer.ini"
fi
sync

[ "$UI" ] || WAS=$(version_of "$FAT/frontend/MiSTer_Frontend")
NOW=$(version_of "$NEW/frontend/MiSTer_Frontend"); VERSIONS=$WAS
[ -z "$NOW" ] || [ "$NOW" = "$WAS" ] || VERSIONS="${WAS:+$WAS  >  }$NOW"
if [ "$UI" ]; then
	for K in 0 1 2 3; do [ ${#TODO[@]} = 0 ] && step $K 1; done; [ ${#TODO[@]} = 0 ] || step 3 1; step 4 2; middle 27 ""
	if [ "$WAS" ]; then t UPDATING ATUALIZANDO; else t INSTALLING INSTALANDO; fi
	title "$T" "$VERSIONS"
fi
trap '' INT TERM HUP # from here on it takes a few seconds, and is not left half done
for FILE in ${TODO[@]+"${TODO[@]}"}; do
	mkdir -p "$FAT/$(dirname "$FILE")"
	mv -f "$NEW/$FILE" "$FAT/$FILE" || broken "cannot write $FILE. Run the installer again" "não consegui gravar $FILE. Rode o instalador de novo"
done
mv -f "$NEW/files.txt" "$FAT/frontend/files.txt"
chmod +x "$FAT/frontend/MiSTer_Frontend" "$FAT"/Scripts/mister_hi_*.sh 2>/dev/null
if ! cmp -s "$NEW/MiSTer.ini" "$INI"; then
	sync # the program is complete before the MiSTer is told to start it
	mv -f "$NEW/MiSTer.ini" "$INI" || broken "cannot change MiSTer.ini. The official menu stays" "não consegui mudar o MiSTer.ini. O menu oficial continua"
	INI_NEW=1
fi
# Later updates come with the Downloader and update_all
grep -qsF "[$ID]" "$FAT/downloader.ini" ||
	printf '[%s]\ndb_url = %s/db.json\n' "$ID" "$URL" > "$FAT/downloader_mister_hi.ini"
rm -f "$FAT/Scripts/mister_hi_install.sh" # its first name
rm -rf "$NEW"; sync

if [ "$UI" ]; then
	for K in 0 1 2 3 4; do D=; [ $K != 2 ] || [ ${#TODO[@]} = 0 ] || D="${#TODO[@]} $OF ${#TODO[@]}"; step $K 1 "$D"; done
	if [ ${#TODO[@]} = 0 ] && [ -z "${INI_NEW:-}" ]; then t "UP TO DATE" "EM DIA"; W=$T; t "You have the newest version." "Você já tem a versão mais nova."; ui_end "$W" 3 "$T"
	else
		for K in 20 21 22 23 24; do row $K; done
		if [ "$WAS" ]; then t UPDATED ATUALIZADO; else t INSTALLED INSTALADO; fi; title "$T" "$VERSIONS"; t "DONE!" "PRONTO!"; W=$T
		if [ "$(cat /tmp/CORENAME 2>/dev/null)" != MENU ] || [ -n "${TEST:-}" ]; then t "Turn the MiSTer off and on to start it." "Desligue e ligue o MiSTer para abrir."; ui_end "$W" 3 "$T"
		else
			big "$W" 3; t "The MiSTer Hi opens after the restart." "O MiSTer Hi abre depois de reiniciar."; at 23 4; ink 4 1; printf '%s' "$T"
			t "Any key: restart now" "Qualquer tecla: reiniciar agora"; middle 27 "$T"; restart; exit 0
		fi
	fi
fi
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
