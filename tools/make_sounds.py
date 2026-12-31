"""Synthesises the reload clicks into assets/sounds (original, no samples)."""
import pathlib
import wave

import numpy as np

RATE = 44100
OUT = pathlib.Path(__file__).resolve().parent.parent / "assets" / "sounds"
rng = np.random.default_rng(7)


def hit(length, tones, decay, noise, noise_decay):
    """Metal on metal: a burst of noise over a few ringing, unrelated tones."""
    t = np.arange(int(length * RATE)) / RATE
    ring = sum(np.sin(2 * np.pi * f * t + rng.random() * 6) * np.exp(-t / (decay * 900 / f)) for f in tones) / len(tones)
    burst = rng.standard_normal(len(t)) * np.exp(-t / noise_decay)
    return ring + noise * np.diff(burst, prepend=0)


def scrape(length, low):
    n = int(length * RATE)
    s = np.convolve(rng.standard_normal(n), np.ones(low) / low, "same")
    return s * np.sin(np.linspace(0, np.pi, n)) ** 0.7


def mix(length, *parts):
    out = np.zeros(int(length * RATE))
    for at, gain, s in parts:
        i = int(at * RATE)
        n = min(len(s), len(out) - i)
        out[i:i + n] += gain * s[:n]
    return out / np.abs(out).max() * 0.8


SOUNDS = {
    "eject": mix(0.35, (0, 1, hit(0.1, (2100, 3400), 0.015, 0.8, 0.004)), (0.03, 0.5, scrape(0.16, 5)),
                 (0.17, 0.7, hit(0.15, (900, 1500), 0.03, 0.4, 0.008))),
    "take": mix(0.25, (0, 0.7, scrape(0.2, 24)), (0.12, 0.35, hit(0.08, (1300, 2600), 0.012, 0.4, 0.004))),
    "insert": mix(0.4, (0, 0.5, scrape(0.09, 6)), (0.08, 1, hit(0.3, (620, 1450, 2300), 0.04, 1.0, 0.007))),
    "rack": mix(0.5, (0, 0.6, scrape(0.13, 4)), (0.12, 0.8, hit(0.15, (1100, 2700), 0.025, 0.9, 0.005)),
                (0.25, 1, hit(0.24, (800, 1900, 3100), 0.035, 1.0, 0.006))),
    "dry": mix(0.12, (0, 1, hit(0.1, (2600, 4100), 0.01, 0.6, 0.003))),
}
OUT.mkdir(parents=True, exist_ok=True)
for name, s in SOUNDS.items():
    with wave.open(str(OUT / f"{name}.wav"), "wb") as w:
        w.setnchannels(1)
        w.setsampwidth(2)
        w.setframerate(RATE)
        w.writeframes((s * 32767).astype("<i2").tobytes())
