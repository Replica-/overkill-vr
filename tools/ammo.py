"""Follow player 1 through a run made with objects=1: weapon, ammo and every small number that changes."""
import glob
import pathlib

out = pathlib.Path(__file__).resolve().parent.parent / "out"
runs = []
for path in sorted(glob.glob(str(out / "objects_*.txt"))):
    rows = [l.split() for l in open(path)]
    player = next(r for r in rows if r[0] == "cPlayer" and int(r[2 + 0x1B8 // 4], 16) == 0)
    p = [int(x, 16) for x in player[2:]]
    gun = next((r for r in rows if r[0] == "cWeapon" and int(r[1], 16) == p[0x224 // 4]), None)
    runs.append((p, [int(x, 16) for x in gun[2:]] if gun else []))
for what, k in (("player", 0), ("weapon", 1)):
    n = min(len(r[k]) for r in runs)
    for i in range(n):
        v = [r[k][i] for r in runs]
        if max(v) < 200 and (len(set(v)) > 1 or (k == 1 and v[0] > 1)):
            print(f"{what} +{i * 4:03x}", *[f"{x:4d}" for x in v])
