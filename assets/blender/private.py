"""Blender writes the user's own folder into every .blend. Blanks the name in it, keeping the length."""
import re
import sys

try:
    from compression import zstd
except ImportError:
    import zstandard as zstd

USER = re.compile(rb"([\\/]Users[\\/])([^\\/\x00]{1,64})", re.I)


def unpack(data):
    if data[:4] != b"\x28\xb5\x2f\xfd":
        return data
    if hasattr(zstd, "decompress") and zstd.__name__ != "zstandard":
        return zstd.decompress(data)
    import io
    return zstd.ZstdDecompressor().stream_reader(io.BytesIO(data), read_across_frames=True).read()


def clean(data):
    plain, found = USER.subn(lambda m: m[1] + b"x" * len(m[2]), unpack(data))
    return (zstd.compress(plain) if zstd.__name__ != "zstandard" else zstd.ZstdCompressor().compress(plain)) if found else data


def clean_file(path):
    with open(path, "rb") as f:
        old = f.read()
    new = clean(old)
    if new != old:
        with open(path, "wb") as f:
            f.write(new)
