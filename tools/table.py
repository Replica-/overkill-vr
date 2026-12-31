"""Dump dwords of HOTD_NG.exe with any string each one points to, and code refs to each slot.

usage: python table.py <exe> <hex va> <count>
"""
import sys

from xref import Image

img = Image(sys.argv[1])
va = int(sys.argv[2], 16)
for i in range(int(sys.argv[3])):
    slot = va + i * 4
    off = slot - img.base
    value = int.from_bytes(img.data[off:off + 4], "little")
    text = img.text_at(value)
    code = [f"{r:08x}" for r, is_code in img.refs(slot) if is_code]
    print(f"{slot:08x}  {value:08x}  {text or '':44} {' '.join(code)}")
