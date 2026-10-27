"""Overview of a recording: segments (notes), pitch, level, stereo correlation, spectrogram PNG.

Usage: python3 -I overview.py file.wav out_dir
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image
from scipy.io import wavfile
from scipy.signal import stft

NOTE_NAMES = "C C# D D# E F F# G G# A A# B".split()


def note_name(f):
    if f <= 0:
        return "-"
    m = 69 + 12 * np.log2(f / 440.0)
    n = int(round(m))
    return f"{NOTE_NAMES[n % 12]}{n // 12 - 1}{(m - n) * 100:+.0f}c"


def f0_estimate(x, sr, fmin=25, fmax=2500):
    """Autocorrelation pitch with parabolic interpolation."""
    x = x - x.mean()
    n = len(x)
    spec = np.fft.rfft(x * np.hanning(n), 2 * n)
    ac = np.fft.irfft(np.abs(spec) ** 2)[:n]
    ac /= ac[0] + 1e-12
    lo, hi = int(sr / fmax), int(sr / fmin)
    k = lo + np.argmax(ac[lo:hi])
    if 1 <= k < n - 1:
        a, b, c = ac[k - 1], ac[k], ac[k + 1]
        k = k + 0.5 * (a - c) / (a - 2 * b + c + 1e-12)
    return sr / k, ac[int(round(k))]


def main():
    path = Path(sys.argv[1])
    out = Path(sys.argv[2])
    sr, x = wavfile.read(path)
    x = x.astype(np.float64) / 32768.0
    L, R = x[:, 0], x[:, 1]
    M = 0.5 * (L + R)
    hop = int(0.01 * sr)
    rms = np.sqrt(np.convolve(M ** 2, np.ones(hop * 4) / (hop * 4), "same"))[::hop]
    db = 20 * np.log10(rms + 1e-9)
    print(f"{path.name}: {len(M) / sr:.2f}s  peak {20 * np.log10(np.abs(x).max()):.1f} dBFS  "
          f"L/R corr {np.corrcoef(L, R)[0, 1]:.3f}  side/mid {20 * np.log10(np.std(L - R) / np.std(L + R)):.1f} dB")
    noise = np.percentile(db, 5)
    print(f"  floor (5th pct) {noise:.1f} dB, median {np.median(db):.1f} dB")
    # segments above floor+12 dB
    active = db > noise + 12
    segs, start = [], None
    for i, a in enumerate(active):
        if a and start is None:
            start = i
        if not a and start is not None:
            if i - start > 10:
                segs.append((start, i))
            start = None
    if start is not None:
        segs.append((start, len(active)))
    for s, e in segs:
        t0, t1 = s * 0.01, e * 0.01
        mid = int((t0 + t1) / 2 * sr)
        win = M[mid - 4096: mid + 4096]
        f0, conf = f0_estimate(win, sr) if len(win) == 8192 else (0, 0)
        print(f"  seg {t0:6.2f}-{t1:6.2f}s  peak {db[s:e].max():6.1f} dB  f0 {f0:8.2f} Hz {note_name(f0):>9} (ac {conf:.2f})")
    # spectrogram image (log freq 30 Hz..16 kHz, 0.01 s/px)
    f, t, Z = stft(M, sr, nperseg=4096, noverlap=4096 - hop)
    S = 20 * np.log10(np.abs(Z) + 1e-9)
    rows = 400
    fl = np.geomspace(30, 16000, rows)
    idx = np.searchsorted(f, fl)
    img = S[idx[::-1], :]
    img = np.clip((img - (img.max() - 90)) / 90, 0, 1)
    Image.fromarray((img * 255).astype(np.uint8)).save(out / (path.stem + "_spec.png"))
    np.save(out / (path.stem + "_rmsdb.npy"), db)


if __name__ == "__main__":
    main()
