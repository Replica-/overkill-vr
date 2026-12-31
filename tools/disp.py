"""Instructions that use a displacement: disp.py exe hex [context]  (linear sweep around byte matches)"""
import sys

from xref import Image

img = Image(sys.argv[1])
want = int(sys.argv[2], 16)
ctx = int(sys.argv[3]) if len(sys.argv) > 3 else 0
lo, hi = img.text
raw = want.to_bytes(4, "little")
seen = set()
for p in img.find_all(raw):
    if not lo <= p < hi:
        continue
    for back in range(7, 1, -1):
        ins = next(img.md.disasm(img.data[p - back:p + 12], img.base + p - back, 1), None)
        if ins and back < ins.size and f"0x{want:x}" in ins.op_str and ins.address not in seen:
            seen.add(ins.address)
            print(f"{ins.address:08x} {ins.mnemonic} {ins.op_str}")
            for i in list(img.md.disasm(img.data[ins.address + ins.size - img.base:][:40], ins.address + ins.size))[:ctx]:
                print("      ", i.mnemonic, i.op_str)
            break
