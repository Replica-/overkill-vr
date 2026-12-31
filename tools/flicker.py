"""Find pictures in a film that differ from both neighbours: scenery that blinks.   flicker.py out/film.mp4 [sheet.png]
A quick turn of the camera is listed too; a HOLE (suddenly much more black) is always a fault."""
import subprocess
import sys

import numpy as np

W, H = 160, 90
raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', sys.argv[1], '-vf', f'scale={W}:{H}', '-f', 'rawvideo', '-pix_fmt', 'gray', '-'],
                     capture_output=True, check=True).stdout
f = np.frombuffer(raw, np.uint8).reshape(-1, H, W).astype(float)
print(len(f), 'pictures')
black = (f <= 17).mean((1, 2))
for i in range(1, len(f) - 1):
    more = black[i] - max(black[i - 1], black[i + 1])
    if more > 0.05:
        print(f'HOLE in picture {i} ({i / 60:.2f} s): {more:.0%} of the picture turns black')
found = []
for n in (1, 2, 3, 4, 6):  # length of the blink
    for i in range(1, len(f) - n):
        a, b, c = f[i - 1], f[i:i + n].mean(0), f[i + n]
        change = np.minimum(np.abs(b - a), np.abs(b - c)) * (np.sign(b - a) == np.sign(b - c))
        part = (change > 14).mean()
        if part > 0.12 and not any(abs(i - j) < 8 for j, _, _ in found):
            found.append((i, n, part))
            print(f'picture {i} ({i / 60:.2f} s): {n} long, {part:.0%} of the picture, {"darker" if b.mean() < a.mean() else "brighter"}')
if len(sys.argv) > 2 and found:
    pick = '+'.join(f'between(n,{i - 1},{i + 1})' for i, _, _ in sorted(found)[:10])
    subprocess.run(['ffmpeg', '-v', 'error', '-y', '-i', sys.argv[1], '-vf', f"select='{pick}',scale=480:-1,tile=6x5",
                    '-frames:v', '1', '-fps_mode', 'passthrough', sys.argv[2]], check=True)
