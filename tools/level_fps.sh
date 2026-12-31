#!/bin/sh
# level_fps.sh <level>: frame rate at 120 Hz and pictures of one level (out/keep/levels2)
cd "$(dirname "$0")/.." && mkdir -p out/keep/levels2
powershell -NoProfile -ExecutionPolicy Bypass -File tools/fps_test.ps1 -Level $1 -Hz 120 | grep -vE '^[0-9]+ %'
grep -E '^frame.*(immersive|cinema)' out/proxy.log | tail -4
for k in 0 1; do f=out/eye_00${k}_right.png; [ -f $f ] || f=out/frame_00$k.png; [ -f $f ] && cp $f out/keep/levels2/L${1}_$k.png; done; true
