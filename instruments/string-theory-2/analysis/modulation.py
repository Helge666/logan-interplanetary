"""Modulation analysis of single partials: instantaneous frequency (cents) and amplitude (dB) over time,
their modulation spectra, and RMS depths.

Usage: python3 -I modulation.py file.wav t0 t1 partial_hz [partial_hz ...]
"""
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import butter, hilbert, sosfiltfilt


def track(x, sr, fc, bw):
    sos = butter(4, [fc - bw, fc + bw], "bandpass", fs=sr, output="sos")
    a = hilbert(sosfiltfilt(sos, x))
    ph = np.unwrap(np.angle(a))
    fi = np.gradient(ph) * sr / (2 * np.pi)
    return fi, np.abs(a)


def mod_spectrum(v, fs):
    v = v - v.mean()
    n = len(v)
    V = np.abs(np.fft.rfft(v * np.hanning(n))) / (np.hanning(n).sum() / 2)
    return np.fft.rfftfreq(n, 1 / fs), V


def main():
    path, t0, t1 = sys.argv[1], float(sys.argv[2]), float(sys.argv[3])
    parts = [float(p) for p in sys.argv[4:]]
    sr, x = wavfile.read(path)
    x = x.astype(np.float64)
    x = (x.mean(axis=1) if x.ndim > 1 else x) / (32768.0 if np.abs(x).max() > 2 else 1.0)
    for fc in parts:
        bw = min(12.0, fc * 0.08)
        fi, am = track(x, sr, fc, bw)
        s, e = int(t0 * sr), int(t1 * sr)
        dec = sr // 200  # 200 Hz control rate
        k = int(sr * 0.01)
        cents = 1200 * np.log2(np.convolve(fi[s:e], np.ones(k) / k, "same")[::dec] / fc)
        adb = 20 * np.log10(np.convolve(am[s:e], np.ones(k) / k, "same")[::dec] + 1e-9)
        cents, adb = cents[20:-20], adb[20:-20]
        f, C = mod_spectrum(cents, 200)
        _, A = mod_spectrum(adb, 200)
        def peak(lo, hi, S):
            sel = (f >= lo) & (f <= hi)
            i = np.argmax(S[sel])
            return f[sel][i], S[sel][i]
        ps, cs = peak(0.3, 1.2, C)
        pf, cf = peak(3.0, 10.0, C)
        pa, aa = peak(0.3, 1.2, A)
        pb, ab = peak(3.0, 10.0, A)
        print(f"  partial {fc:7.1f} Hz: pitch RMS {np.std(cents):5.2f} c, peak-peak {np.ptp(cents):5.1f} c | "
              f"slow {ps:.2f} Hz {cs:5.2f} c, fast {pf:.2f} Hz {cf:5.2f} c | "
              f"AM RMS {np.std(adb):4.1f} dB, slow {pa:.2f} Hz {aa:4.1f} dB, fast {pb:.2f} Hz {ab:4.1f} dB")


if __name__ == "__main__":
    main()
