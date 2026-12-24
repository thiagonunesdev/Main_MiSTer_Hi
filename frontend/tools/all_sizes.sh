#!/bin/sh
# sh all_sizes.sh <viewtest> <game.png> <cover.png> <wallpaper> <info.txt> <console.png> <folder for the pictures>
# Every screen of the menu in every resolution of the MiSTer and in all three sizes. Each has to draw
# the same in parts as at once, inside its room. Then, on the MiSTer itself: res_test.sh with TABS=3
E=$1; A="$2 $3 $4 $5"; X=$6; D=$7; BAD=0
for Z in 0 1 2; do for M in 1920x1080 1280x720 1280x1440 720x480 1280x240 2560x810 1024x768 720x576 1280x1024 800x600 640x480 1366x768 1024x600 1920x1440 2048x1536; do
	mkdir -p "$D/$Z"
	VT_SMALL=$Z VT_MODE=$((${M%x*} * 10000 + ${M#*x})) "$E" $A "$D/$Z/" "$X" < /dev/null | tail -1 | grep -qx "0 failures" || { echo "FAIL $M size $Z"; BAD=1; }
done; done
[ $BAD = 0 ] && echo "all resolutions and sizes ok"
exit $BAD
