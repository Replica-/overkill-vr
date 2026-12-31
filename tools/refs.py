"""Code and data that refer to addresses: refs.py exe address ..."""
import sys

from xref import Image

img = Image(sys.argv[1])
for a in sys.argv[2:]:
    va = int(a, 16)
    print(a, "code", *[f"{r:08x}" for r, c in img.refs(va) if c],
          "| data", *[f"{p + img.base:08x}" for p in img.find_all(va.to_bytes(4, "little"))][:12])
