#!/bin/sh
# Boot System 7.6.1 on Basilisk68k (IIci, 640x480 on Xvfb :99) from a copy of
# the test disk, optionally with an app in Startup Items, take screenshots and
# shut the Mac down with Special > Shut Down (never kill a running guest).
#
# usage: run-mac.sh <out dir> [app.bin (MacBinary)]
# env:   WAIT (seconds before the screenshot, default 60), SHOTS (extra
#        screenshot delays, e.g. "10 20"), DEST (HFS path of the app, default
#        ":System Folder:Startup Items:ELinks")
set -u
OUT=$1; APP=${2:-}
HERE=$(cd "$(dirname "$0")" && pwd)
WAIT=${WAIT:-60}
mkdir -p "$OUT"
IMG=/home/macemutest/bii-hdd/elinks-run.img
cp --sparse=always /home/macemutest/bii-hdd/system7-fresh.img $IMG && chown macemutest: $IMG
if [ -n "$APP" ]; then
	hmount $IMG >/dev/null || exit 1
	hmkdir ":System Folder:Startup Items" 2>/dev/null
	hcopy -m "$APP" "${DEST:-:System Folder:Startup Items:ELinks}" || { humount >/dev/null; exit 1; }
	humount >/dev/null
fi
cat > /tmp/elinks-mac.prefs <<P
rom /home/macemutest/roms/IICI.ROM
disk $IMG
ramsize 67108864
modelid 5
screen win/640/480
nogui true
nocdrom true
nosound true
ignoresegv true
hardcursor true
jit false
P
chmod 644 /tmp/elinks-mac.prefs
Xvfb :99 -screen 0 1280x1024x24 >/dev/null 2>&1 &
XPID=$!; sleep 2
runuser -u macemutest -- env DISPLAY=:99 HOME=/home/macemutest/bii-home XDG_RUNTIME_DIR=/tmp/runtime-macemutest /home/macemutest/b68k/basilisk68k --config /tmp/elinks-mac.prefs > "$OUT/emu.log" 2>&1 &
sleep 3; EPID=$(pgrep -f '^/home/macemutest/b68k/basilisk68k' | head -1); echo "emu pid $EPID"
n=0; for d in ${SHOTS:-}; do sleep "$d"; n=$((n+1)); DISPLAY=:99 import -window root -crop 640x480+320+272 "$OUT/shot-$n.png"; done
sleep "$WAIT"; DISPLAY=:99 import -window root -crop 640x480+320+272 "$OUT/shot-final.png"
for t in 1 2 3 4; do [ -d /proc/$EPID ] || break; sh "$HERE/mac-shutdown.sh"; for i in $(seq 1 60); do [ -d /proc/$EPID ] || break; sleep 1; done; done
if [ -d /proc/$EPID ]; then echo "EMULATOR STILL RUNNING pid $EPID; Xvfb left up"; exit 1; fi
echo "guest shut down cleanly"; kill $XPID; wait $XPID 2>/dev/null
