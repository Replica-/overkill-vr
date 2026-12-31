"""Direct calls and jumps to functions: calls.py exe address ..."""
import sys

from xref import Image

img = Image(sys.argv[1])
lo, hi = img.text
want = {int(a, 16): [] for a in sys.argv[2:]}
d = img.data
for i in range(lo, hi - 5):
    if d[i] in (0xE8, 0xE9):
        t = img.base + i + 5 + int.from_bytes(d[i + 1:i + 5], "little", signed=True)
        if t in want:
            want[t].append(f"{img.base + i:08x}")
for t, c in want.items():
    print(f"{t:08x}", len(c), *c[:24])
