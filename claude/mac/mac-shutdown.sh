#!/bin/sh
# Special > Shut Down in the Finder of the System 7.6.1 test disk, on a
# 640x480 Mac screen centred on a 1280x1024 Xvfb :99. Needs "hardcursor true"
# in the emulator prefs, so that clicks are not taken for mouse grabbing.
#
# Each try first clicks the desktop at the right of the screen, so that the
# Finder is in front even if an application's window is. The item is only
# released on when the screen shows Special open and Shut Down highlighted;
# otherwise the menu is left without choosing.
#
# SHUTY: screen y of Shut Down (default 411; 391 on the 512 MB System 7.6.1
# disk, whose Special menu has no items below Shut Down).
export DISPLAY=:99
SHUTY=${SHUTY:-411}

dark() { # mean red level of a screen area (0 = black)
	import -window root png:- | convert - -crop "$1" -channel R -separate -format '%[fx:mean]' info:
}

for try in 1 2 3 4 5; do
	xdotool mousemove 900 700; sleep 0.3
	xdotool mousedown 1; sleep 0.2; xdotool mouseup 1; sleep 1.5
	xdotool mousemove 550 283; sleep 0.3; xdotool mousemove 552 281; sleep 0.3
	xdotool mousedown 1; sleep 0.3; xdotool mousemove 553 282; sleep 1
	if [ "$(echo "$(dark 50x14+525+275) < 0.4" | bc)" = 1 ]; then
		for y in 300 340 $((SHUTY - 30)) $((SHUTY - 11)) $SHUTY; do xdotool mousemove 568 $y; sleep 0.2; done
		sleep 0.5
		if [ "$(echo "$(dark 120x12+530+$((SHUTY - 6))) < 0.4" | bc)" = 1 ]; then
			xdotool mouseup 1; echo "Shut Down chosen (try $try)"; exit 0
		fi
	fi
	xdotool mousemove 900 700; sleep 0.3; xdotool mouseup 1; sleep 1
done
echo "Shut Down not chosen"; exit 1
