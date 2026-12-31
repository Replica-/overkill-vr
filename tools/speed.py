"""Game time against real time between the first two captures of a run with objects=1."""
import os
import pathlib
import struct

out = pathlib.Path(__file__).resolve().parent.parent / "out"
r = []
for i in (0, 1):
    p = out / f"objects_00{i}.txt"
    w = [l.split() for l in open(p) if l.startswith("cWeapon ")][0][2:]
    r.append((os.path.getmtime(p), struct.unpack("<f", struct.pack("<I", int(w[0x758 // 4], 16)))[0]))
print(f"real {r[1][0] - r[0][0]:.2f} s, game {r[1][1] - r[0][1]:.2f} s")
