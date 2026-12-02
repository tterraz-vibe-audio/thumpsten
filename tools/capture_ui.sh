#!/bin/bash
# Thumpsten - screenshot of the standalone interface under Wine (test tool, not shipped).
#   tools/capture_ui.sh EXE OUT.png     (run from the root of the repository)
# EXE: standalone built with the demo flags (LISEZMOI.md, "Pour reprendre").  Waits until the
# window (SIZE) is viewable and keeps the image only if it has that size: Wine first makes a
# temporary window of the same name, and import on a vanished window grabs the whole screen.
# Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
EXE=$1; OUT=$2; SIZE=${SIZE:-1240x840}   # 1240x948 with the keyboard shown
export WINEPREFIX="$PWD/build/wineprefix"
WINEDEBUG=-all wine "$EXE" >/dev/null 2>&1 &
sleep 4
OK=0
for i in $(seq 1 30); do
    W=$(xwininfo -root -tree | grep "$SIZE" | grep -i "thumpsten" | tail -1 | awk '{print $1}')
    if [ -n "$W" ] && xwininfo -id "$W" 2>/dev/null | grep -q "IsViewable"; then
        sleep 2
        if import -window "$W" "$OUT.tmp.png" 2>/dev/null &&
           [ "$(identify -format %wx%h "$OUT.tmp.png")" = "$SIZE" ]; then
            mv "$OUT.tmp.png" "$OUT"; OK=1; break
        fi
    fi
    rm -f "$OUT.tmp.png"; sleep 1
done
wineserver -k 2>/dev/null; wineserver -w
[ $OK = 1 ] && echo "captured $OUT" || { echo "FAILED $OUT"; exit 1; }
