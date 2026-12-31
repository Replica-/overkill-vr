"""Cuts the reload sounds in assets/sounds out of recordings made from text with Stable Audio 3 Medium.

make_sounds.py <folder with the takes>     (which take, and how much of it, is in CUTS; seeds are in the names)
"""
import pathlib
import sys
import wave

import numpy as np

OUT = pathlib.Path(__file__).resolve().parent.parent / "assets" / "sounds"
CUTS = {  # name: take, seconds kept before and after the loudest moment, loudness
    "eject": ("eject_101", 0.06, 0.24, 0.8),
    "take": ("take_103", 0.10, 0.26, 0.7),
    "insert": ("insert_103", 0.03, 0.27, 0.95),
    "rack": ("rack_103", 0.03, 0.16, 0.85),    # back
    "slam": ("rack_102", 0.05, 0.22, 0.95),    # forward again
    "dry": ("dry_101", 0.01, 0.22, 0.7),
}
for name, (take, before, after, loud) in CUTS.items():
    with wave.open(str(pathlib.Path(sys.argv[1]) / f"{take}.wav")) as w:
        rate = w.getframerate()
        s = np.frombuffer(w.readframes(w.getnframes()), "<i2").reshape(-1, w.getnchannels()).mean(1) / 32768
    peak = int(np.argmax(np.abs(s)))
    s = s[max(peak - int(before * rate), 0):peak + int(after * rate)].copy()
    loudest = np.abs(s).max()
    first = max(int(np.argmax(np.abs(s) > 0.08 * loudest)) - rate // 500, 0)  # begins at once
    s = s[first:]
    s[:rate // 1000] *= np.linspace(0, 1, rate // 1000)
    s[-rate // 25:] *= np.linspace(1, 0, rate // 25) ** 2
    s *= loud / loudest
    with wave.open(str(OUT / f"{name}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(rate)
        w.writeframes((s * 32767).astype("<i2").tobytes())
    print(f"{name}: {len(s) / rate:.2f} s, begins {first / rate:.3f} s into the cut")
