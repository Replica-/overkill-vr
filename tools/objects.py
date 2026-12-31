"""Compare dumps of live objects (objects=1): objects.py class file [file ...]

Prints the fields that differ between objects or between dumps, small numbers in decimal.
"""
import struct
import sys

rows = []
for path in sys.argv[2:]:
    for line in open(path):
        w = line.split()
        if w[0] == sys.argv[1]:
            rows.append((path[-7:-4], w[1], [int(x, 16) for x in w[2:]]))
print("dump   ", *[r[0].rjust(10) for r in rows])
print("object ", *[r[1].rjust(10) for r in rows])


def show(v):
    if v == 0xFFFFFFFF:
        return "-1"
    if v < 4096:
        return str(v)
    f = struct.unpack("<f", struct.pack("<I", v))[0]
    return f"{f:.4g}f" if 1e-3 < abs(f) < 1e5 else f"{v:x}"


for i in range(min(len(r[2]) for r in rows)):
    vals = [r[2][i] for r in rows]
    if len(set(vals)) > 1:
        print(f"+{i * 4:04x}  ", *[show(v).rjust(10) for v in vals])
