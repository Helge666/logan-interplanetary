"""Isolate registers from Cello_viola_violin.wav by phase-coherent subtraction.

The recording holds a C-E-G chord three times: cello, cello+viola, cello+viola+violin (dry, no ensemble).
Dividers run freely, so every partial keeps a deterministic phase across the gaps.
1. refine each note's f0 from the phase slope of its fundamental over the cello section
2. fit complex partial amplitudes in each section, propagated to a common time origin
3. viola = S2 - S1, violin = S3 - S2   (per partial, complex)

Usage: python3 -I register_split.py file.wav
"""
import sys

import numpy as np

sys.path.insert(0, ".")
from harmonics import fit, load  # noqa: E402

SECTIONS = [(1.2, 3.0), (4.6, 6.8), (8.4, 11.4)]
F0_GUESS = [261.772, 329.430, 391.722]


def complex_amp(path, t0, t1, freqs):
    seg, sr = load(path, t0, t1)
    seg = seg[: int(sr * 1.5)]
    amp, ph, _ = fit(seg, sr, freqs)
    # phase referred to absolute time 0
    return amp * np.exp(1j * (ph - 2 * np.pi * freqs * t0))


def refine_f0(path, f0):
    """Slope of fundamental phase over the cello section (two 0.5 s windows 1.3 s apart)."""
    for _ in range(3):
        a = complex_amp(path, 1.2, 1.7, np.array([f0]))
        b = complex_amp(path, 2.5, 3.0, np.array([f0]))
        d = np.angle(b[0] / a[0])
        f0 = f0 + d / (2 * np.pi * 1.3)
    return f0


def main():
    path = sys.argv[1]
    f0s = [refine_f0(path, f) for f in F0_GUESS]
    print("refined f0:", ", ".join(f"{f:.4f}" for f in f0s))
    # partial list: harmonics of every chord note, plus octave registers (2x, 4x f0)
    parts = {}
    for i, f0 in enumerate(f0s):
        for k in range(1, 40):
            f = k * f0
            if f > 9000:
                break
            key = round(f, 1)
            if not any(abs(key - p) < 1.5 for p in parts):
                parts[key] = f
    freqs = np.array(sorted(parts.values()))
    S = [complex_amp(path, t0, t1, freqs) for t0, t1 in SECTIONS]
    cello, viola, violin = S[0], S[1] - S[0], S[2] - S[1]
    # consistency: compare cello estimate from section 1 against 2 (no change expected below viola's f0)
    print(f"{'freq':>9} {'cello':>7} {'viola':>7} {'violin':>7}   owner (note,harm of C4/E4/G4)")
    rows = []
    for f, c, v, w in zip(freqs, cello, viola, violin):
        own = [(i, f / f0) for i, f0 in enumerate(f0s) if abs(f / f0 - round(f / f0)) * f0 < 1.5]
        lab = " ".join(f"{'CEG'[i]}{round(k)}" for i, k in own)
        db = [20 * np.log10(abs(z) + 1e-9) for z in (c, v, w)]
        print(f"{f:9.2f} {db[0]:7.1f} {db[1]:7.1f} {db[2]:7.1f}   {lab}")
        rows.append((f, *db))
    np.save("registers.npy", np.array(rows))


if __name__ == "__main__":
    main()
