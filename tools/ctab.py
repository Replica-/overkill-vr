"""Read the constant tables out of dumped D3D9 shaders and summarise a frame trace.

usage: python ctab.py <out dir> <trace number>
"""
import collections
import pathlib
import re
import struct
import sys


def constants(path):
    """[(name, register set, register, count)] from the shader's CTAB comment."""
    data = path.read_bytes()
    pos = data.find(b"CTAB")
    if pos < 0:
        return []
    base = pos + 4
    _, _, _, count, info, _, _ = struct.unpack_from("<7I", data, base)
    result = []
    for i in range(count):
        name, regset, reg, regs = struct.unpack_from("<IHHH", data, base + info + i * 20)
        text = data[base + name:].split(b"\0")[0].decode("ascii", "replace")
        result.append((text, "bifs"[regset], reg, regs))
    return result


def main():
    out = pathlib.Path(sys.argv[1])
    trace = (out / f"trace_{int(sys.argv[2]):03d}.txt").read_text().splitlines()
    used = collections.Counter()
    print("--- passes")
    draws, shaders, target = 0, collections.Counter(), "(start)"
    flags = collections.Counter()

    def flush():
        if draws:
            print(f"{draws:4} draws, {len(shaders)} vs, z/zw/blend {dict(flags)} -> {target}")

    for line in trace:
        if line.startswith(("target 0", "stretch-to")):
            flush()
            draws, shaders, flags, target = 0, collections.Counter(), collections.Counter(), line
        m = re.match(r"draw \d+ \S+ prims=\d+ vs=(\S+) ps=\S+ z=(\d) zw=(\d) blend=(\d)", line)
        if m:
            draws += 1
            shaders[m[1]] += 1
            used[m[1]] += 1
            flags["/".join(m.groups()[1:])] += 1
    flush()

    print("--- vertex shader constants, by layout")
    layouts = collections.defaultdict(lambda: [0, 0])
    for vs, n in used.items():
        path = out / "shaders" / f"vs_{vs}.bin"
        names = tuple(constants(path)) if path.exists() else ("?",)
        layouts[names][0] += 1
        layouts[names][1] += n
    for names, (count, n) in sorted(layouts.items(), key=lambda kv: -kv[1][1])[:25]:
        text = " ".join(f"{a}:{b}{c}+{d}" for a, b, c, d in names) if names != ("?",) else "?"
        print(f"{n:4} draws, {count} shaders: {text[:330]}")


if __name__ == "__main__":
    main()
