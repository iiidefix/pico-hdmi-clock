#!/bin/sh
# Usage: set_time.sh [SERIAL]
# Sets the clock to this computer's time with the serial command "T<unix time>".
# Run it on the computer the board is plugged into. With several boards, SERIAL
# (part of the USB serial number) picks one. On another computer:
#	ssh root@HOST sh -s -- [SERIAL] < set_time.sh
set -e
port=$(ls /dev/serial/by-id/*"$1"*-if00 2>/dev/null | head -n 1)
[ -n "$port" ] || { echo "no board found"; exit 1; }
stty -F "$port" raw -echo 115200
exec 3<>"$port"
printf 'T%s\r' "$(date +%s.%N)" >&3
# --foreground: over SSH the port becomes the shell's controlling terminal, and
# a background process group could not read from it.
timeout --foreground 1 grep -a -m 1 '^time' <&3
