"""Find strings in HOTD_NG.exe and the code that refers to them (read-only).

usage: python xref.py <exe> <string> [<string> ...]
       python xref.py <exe> --dis <hex va> [instruction count]
"""
import sys

import capstone
import pefile

sys.stdout.reconfigure(encoding="utf-8", errors="replace")


class Image:
    def __init__(self, path):
        pe = pefile.PE(path, fast_load=True)
        self.base = pe.OPTIONAL_HEADER.ImageBase
        self.data = pe.get_memory_mapped_image()
        text = pe.sections[0]
        self.text = (text.VirtualAddress, text.VirtualAddress + text.Misc_VirtualSize)
        self.md = capstone.Cs(capstone.CS_ARCH_X86, capstone.CS_MODE_32)

    def find_all(self, needle):
        pos = self.data.find(needle)
        while pos >= 0:
            yield pos
            pos = self.data.find(needle, pos + 1)

    def refs(self, va):
        lo, hi = self.text
        for pos in self.find_all(va.to_bytes(4, "little")):
            yield self.base + pos, lo <= pos < hi

    def text_at(self, va):
        off = va - self.base
        if not 0 <= off < len(self.data):
            return None
        raw = self.data[off:off + 64].split(b"\0")[0]
        if len(raw) >= 4 and all(32 <= c < 127 for c in raw):
            return raw.decode("ascii")
        return None

    def dis(self, va, count):
        off = va - self.base
        for ins in self.md.disasm(self.data[off:off + count * 15], va, count):
            note = ""
            for word in ins.op_str.replace("[", " ").replace("]", " ").replace(",", " ").split():
                if word.startswith("0x"):
                    text = self.text_at(int(word, 16))
                    if text:
                        note = f'   ; "{text}"'
            print(f"{ins.address:08x}  {ins.mnemonic:7} {ins.op_str}{note}")


def main():
    img = Image(sys.argv[1])
    if sys.argv[2] == "--dis":
        img.dis(int(sys.argv[3], 16), int(sys.argv[4]) if len(sys.argv) > 4 else 60)
        return
    for name in sys.argv[2:]:
        for pos in img.find_all(name.encode("ascii") + b"\0"):
            va = img.base + pos
            refs = [f"{r:08x}{'' if code else ' (data)'}" for r, code in img.refs(va)]
            print(f"{name!r} at {va:08x}: {', '.join(refs) or 'no refs'}")


if __name__ == "__main__":
    main()
