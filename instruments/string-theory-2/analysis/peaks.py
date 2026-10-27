"""List spectral peaks of a time window (long FFT), and estimate fundamental via harmonic sieve.

Usage: python3 -I peaks.py file.wav t0 t1 [n_peaks]
"""
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import find_peaks

NOTE_NAMES = "C C# D D# E F F# G G# A A# B".split()


def note_name(f):
    m = 69 + 12 * np.log2(f / 440.0)
    n = int(round(m))
    return f"{NOTE_NAMES[n % 12]}{n // 12 - 1}{(m - n) * 100:+.0f}c"


def spectrum(path, t0, t1):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64) / 32768.0
    if x.ndim > 1:
        x = x.mean(axis=1)
    seg = x[int(t0 * sr): int(t1 * sr)]
    n = len(seg)
    w = np.blackman(n)
    X = np.abs(np.fft.rfft(seg * w)) / (w.sum() / 2)
    f = np.fft.rfftfreq(n, 1 / sr)
    return f, 20 * np.log10(X + 1e-12), sr


def main():
    path, t0, t1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    npk = int(sys.argv[4]) if len(sys.argv) > 4 else 30
    f, db, sr = spectrum(path, t0, t1)
    df = f[1]
    pk, _ = find_peaks(db, height=db.max() - 70, distance=max(1, int(8 / df)))
    pk = pk[np.argsort(db[pk])[::-1]][:npk]
    pk = np.sort(pk)
    for k in pk:
        # parabolic interpolation
        a, b, c = db[k - 1], db[k], db[k + 1]
        d = 0.5 * (a - c) / (a - 2 * b + c)
        fk = (k + d) * df
        print(f"  {fk:9.2f} Hz  {b - 0.25 * (a - c) * d:7.1f} dB  {note_name(fk)}")


if __name__ == "__main__":
    main()
