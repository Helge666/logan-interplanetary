"""Noise and hum profile of a pause relative to the adjacent signal.

Prints the pause's 1/3-octave noise levels relative to the signal's total RMS (dB, per band) and the
levels of the 50 Hz hum harmonics relative to the signal RMS.

Usage: python3 -I noise_profile.py file.wav pause_t0 pause_t1 signal_t0 signal_t1 [label]
"""
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import welch

CENTERS = [31.5 * 2 ** (i / 3) for i in range(28)]  # 31.5 Hz .. 16 kHz


def load(path):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64)
    x = x.mean(axis=1) if x.ndim > 1 else x
    return sr, x / (32768.0 if np.abs(x).max() > 2 else 1.0)


def main():
    path, p0, p1, s0, s1 = sys.argv[1], *map(float, sys.argv[2:6])
    label = sys.argv[6] if len(sys.argv) > 6 else path
    sr, x = load(path)
    pause = x[int(p0 * sr): int(p1 * sr)]
    sig = x[int(s0 * sr): int(s1 * sr)]
    ref = 10 * np.log10(np.mean(sig ** 2))
    n = min(len(pause), 16384)
    f, p = welch(pause, sr, nperseg=n)
    bands = []
    for c in CENTERS:
        sel = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        bands.append(10 * np.log10(p[sel].sum() * (f[1] - f[0]) + 1e-30) - ref if sel.any() else np.nan)
    total = 10 * np.log10(np.mean(pause ** 2)) - ref
    hum = []
    for h in (50, 100, 150, 200, 250, 300):
        sel = (f > h - 4) & (f < h + 4)
        hum.append(10 * np.log10(p[sel].max() * (f[1] - f[0]) * 1.5 + 1e-30) - ref)
    print(f"{label}: pause total {total:.1f} dB rel. signal")
    print("  bands  " + " ".join(f"{c:6.0f}" for c in CENTERS))
    print("  dB     " + " ".join(f"{v:6.1f}" for v in bands))
    print("  hum 50..300 Hz: " + " ".join(f"{v:6.1f}" for v in hum))


if __name__ == "__main__":
    main()
