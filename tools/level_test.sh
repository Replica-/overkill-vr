#!/bin/sh
# level_test.sh <level>: plays one level headless; pictures go to out/keep/levels2
cd "$(dirname "$0")/.." && mkdir -p out/keep/levels2
powershell -NoProfile -ExecutionPolicy Bypass -File tools/run_test.ps1 -Level $1 $([ "$1" = 0 ] || echo -Play) -Settings "eye_size=1440" -At "${2:-2,9}" -Script '0.02:none' -MaxSeconds 80 > out/run.txt
echo "== level $1"; grep -E 'FAILED|visible' out/run.txt; grep -E '^capture' out/proxy.log | cut -c1-90
grep -E '^frame.*(immersive|cinema)' out/proxy.log | tail -6
for k in 0 1; do f=out/eye_00${k}_right.png; [ -f $f ] || f=out/frame_00$k.png; [ -f $f ] && cp $f out/keep/levels2/L${1}_$k.png; done; true
