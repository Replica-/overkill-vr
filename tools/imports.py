"""List the call sites of imported functions in HOTD_NG.exe.

usage: python imports.py <exe> <regex>
"""
import re
import sys

import pefile

path, pattern = sys.argv[1], re.compile(sys.argv[2], re.I)
pe = pefile.PE(path)
data = pe.get_memory_mapped_image()
base = pe.OPTIONAL_HEADER.ImageBase
text = pe.sections[0]
lo, hi = text.VirtualAddress, text.VirtualAddress + text.Misc_VirtualSize
for lib in pe.DIRECTORY_ENTRY_IMPORT:
    for imp in lib.imports:
        name = (imp.name or b"#%d" % (imp.ordinal or 0)).decode()
        if not pattern.search(name):
            continue
        needle = imp.address.to_bytes(4, "little")
        sites, pos = [], data.find(needle, lo, hi)
        while pos >= 0:
            sites.append(f"{base + pos - 2:08x}")
            pos = data.find(needle, pos + 1, hi)
        print(f"{lib.dll.decode():14} {name:32} slot {imp.address:08x}  used at {' '.join(sites) or '-'}")
