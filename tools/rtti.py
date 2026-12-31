"""Virtual tables of a C++ class: rtti.py exe ClassName ..."""
import sys

from xref import Image

img = Image(sys.argv[1])
d32 = lambda va: int.from_bytes(img.data[va - img.base:va - img.base + 4], "little")
for name in sys.argv[2:]:
    for p in img.find_all(b".?AV" + name.encode() + b"@@\0"):
        td = p + img.base - 8
        for q in img.find_all(td.to_bytes(4, "little")):
            col = q + img.base - 12
            if d32(col) != 0 or q % 4:
                continue
            for r in img.find_all(col.to_bytes(4, "little")):
                vt = r + img.base + 4
                code = [f"{x:08x}" for x, c in img.refs(vt) if c]
                print(f"{name}: vtable {vt:08x} (object offset {d32(col + 4):x}), set at", *code[:8])
