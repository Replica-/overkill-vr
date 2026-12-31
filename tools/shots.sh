# shots.sh <folder> <weapon1 ...>: a run per weapon with three shots, slowed down for the camera. Pictures and log go to out/keep/<folder>.
cd "$(dirname "$0")/.."; d=out/keep/$1; mkdir -p "$d"; shift
for w in "$@"; do
    powershell -NoProfile -ExecutionPolicy Bypass -File tools/play_test.ps1 'shoot 3 0.12 0.9' -Settings "weapon1=$w eye_size=1800 effect_time=6 crosshair=2" | grep -E 'FAILED|cannot'
    for n in 0 1 2; do cp out/eye_00${n}_right.bmp "$d/w${w}_$n.bmp"; done
    cp out/proxy.log "$d/w$w.log"
    echo "weapon $w: $(grep -E '^weapon [0-9a-f]{8}' out/proxy.log | tail -1), $(grep -c '^shot' out/proxy.log) shots"
done
