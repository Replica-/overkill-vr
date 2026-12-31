"""Print constants of the game: const.py exe address[:f|d|i|s] ..."""
import struct
import sys

import pefile

pe = pefile.PE(sys.argv[1], fast_load=True)
for a in sys.argv[2:]:
    addr, _, kind = a.partition(":")
    raw = pe.get_data(int(addr, 16) - pe.OPTIONAL_HEADER.ImageBase, 64)
    kind = kind or "d"
    print(addr, raw.split(b"\0")[0] if kind == "s" else struct.unpack_from("<" + kind, raw)[0])
