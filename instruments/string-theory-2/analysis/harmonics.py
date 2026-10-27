"""Least-squares harmonic fit for several simultaneous notes (phase-locked partials are shared bins).

For every partial frequency (union of k*f0_i, merged when closer than 1.5 Hz) a complex
amplitude is fitted over the window. Frequencies are refined first by maximizing the fit energy.

Usage: python3 -I harmonics.py file.wav t0 t1 f0_1 [f0_2 ...] [--fmax 8000] [--npy out.npy]
"""
import sys

import numpy as np
from scipy.io import wavfile


def load(path, t0, t1):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64) / 32768.0
    if x.ndim > 1:
        x = x.mean(axis=1)
    return x[int(t0 * sr): int(t1 * sr)], sr


def fit(seg, sr, freqs):
    t = np.arange(len(seg)) / sr
    A = np.concatenate([np.cos(2 * np.pi * np.outer(t, freqs)), np.sin(2 * np.pi * np.outer(t, freqs))], axis=1)
    coef, *_ = np.linalg.lstsq(A, seg, rcond=None)
    n = len(freqs)
    amp = np.hypot(coef[:n], coef[n:])
    resid = seg - A @ coef
    return amp, np.arctan2(-coef[n:], coef[:n]), np.sqrt(np.mean(resid ** 2))


def refine(seg, sr, f0):
    """Refine f0 on its first few harmonics."""
    best = (0, f0)
    for d in np.linspace(-0.004, 0.004, 41):
        f = f0 * (1 + d)
        amp, _, _ = fit(seg[: int(sr * 0.5)], sr, f * np.arange(1, 5))
        e = np.sum(amp ** 2)
        if e > best[0]:
            best = (e, f)
    return best[1]


def main():
    args = sys.argv[1:]
    fmax = 8000.0
    npy = None
    if "--fmax" in args:
        i = args.index("--fmax"); fmax = float(args[i + 1]); del args[i:i + 2]
    if "--npy" in args:
        i = args.index("--npy"); npy = args[i + 1]; del args[i:i + 2]
    path, t0, t1 = args[0], float(args[1]), float(args[2])
    f0s = [float(a) for a in args[3:]]
    seg, sr = load(path, t0, t1)
    seg = seg[: int(sr * 1.5)]  # 1.5 s is plenty and keeps lstsq fast
    f0s = [refine(seg, sr, f) for f in f0s]
    partials = []  # (freq, [(note_index, harmonic)])
    for i, f0 in enumerate(f0s):
        k = 1
        while k * f0 < fmax:
            fk = k * f0
            for p in partials:
                if abs(p[0] - fk) < 1.5:
                    p[1].append((i, k)); break
            else:
                partials.append([fk, [(i, k)]])
            k += 1
    partials.sort()
    freqs = np.array([p[0] for p in partials])
    amp, ph, res = fit(seg, sr, freqs)
    print("f0:", ", ".join(f"{f:.3f}" for f in f0s), f"| residual {20*np.log10(res+1e-12):.1f} dB")
    rows = []
    for p, a, q in zip(partials, amp, ph):
        owners = " ".join(f"n{i}h{k}" for i, k in p[1])
        print(f"  {p[0]:9.2f} Hz {20*np.log10(a+1e-12):7.1f} dB  ph {q:+.2f}  {owners}")
        rows.append((p[0], a, q))
    if npy:
        np.save(npy, np.array(rows))


if __name__ == "__main__":
    main()
