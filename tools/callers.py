"""Code that uses imported functions: callers.py exe Name ..."""
import sys

import capstone
import pefile

pe = pefile.PE(sys.argv[1])
base = pe.OPTIONAL_HEADER.ImageBase
text = pe.sections[0]
code, start = text.get_data(), base + text.VirtualAddress
for lib in pe.DIRECTORY_ENTRY_IMPORT:
    for imp in lib.imports:
        name = (imp.name or b"").decode()
        if name in sys.argv[2:]:
            needle, pos, hits = imp.address.to_bytes(4, "little"), -1, []
            while (pos := code.find(needle, pos + 1)) >= 0:
                hits.append(f"{start + pos - 2:08x}")
            print(name, f"{imp.address:08x}", *hits)
