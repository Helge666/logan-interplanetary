"""Fit the RC keyer waveform model to measured harmonic amplitudes.

Waveform per period T:  0 for 0 <= t < w  (discharge pulse),  1 - exp(-(t - w)/tau) for w <= t < T.
Spectrum = per-note waveform * shared filter:
  - high-pass, 1st order, corner fh (register filter / coupling)
  - low-pass 1st order 4.2 kHz (LM3900 summer, fixed)
  - low-pass n-th order Butterworth-like, corner fl (BBD anti-alias / reconstruction, MP3)

Input: .npy files from harmonics.py (--npy), each with rows (freq, amp, phase), and the f0 list.

Usage: python3 -I fit_keyer.py rows.npy f0_1 f0_2 ... [--lp-order N]
"""
import sys

import numpy as np
from scipy.optimize import least_squares


def wave_harmonics(w_rel, tau_rel, kmax, n=4096):
    t = np.arange(n) / n
    x = np.where(t < w_rel, 0.0, 1.0 - np.exp(-(t - w_rel) / max(tau_rel, 1e-4)))
    X = np.fft.rfft(x) / n
    return np.abs(X[1:kmax + 1]) * 2


def filt(f, fh, fl, order):
    s = 1j * f
    hp = s / (s + fh)
    lp1 = 1 / (1 + s / 4200.0)
    lp = 1 / np.sqrt(1 + (f / fl) ** (2 * order))
    return np.abs(hp * lp1) * lp


def main():
    args = sys.argv[1:]
    order = 4
    if "--lp-order" in args:
        i = args.index("--lp-order"); order = int(args[i + 1]); del args[i:i + 2]
    rows = np.load(args[0])
    f0s = [float(a) for a in args[1:]]
    # assign measured partials uniquely to (note, k); skip shared ones
    data = []
    for f, a, _ in rows:
        owners = [(i, round(f / f0)) for i, f0 in enumerate(f0s) if abs(f - round(f / f0) * f0) < 1.5]
        if len(owners) == 1 and a > 10 ** (-90 / 20):
            data.append((owners[0][0], owners[0][1], f, 20 * np.log10(a)))
    data = np.array(data)
    nn = len(f0s)
    kmax = int(data[:, 1].max())

    def model(p):
        fh, fl = np.exp(p[0]), np.exp(p[1])
        out = []
        for i, k, f, _ in data:
            i, k = int(i), int(k)
            w, tau, g = p[2 + 3 * i: 5 + 3 * i]
            h = wave_harmonics(w, tau, kmax)[k - 1]
            out.append(20 * np.log10(h * filt(f, fh, fl, order) + 1e-9) + g)
        return np.array(out)

    best = None
    for w0 in (0.02, 0.08, 0.15):
        for t0 in (0.05, 0.2, 0.5):
            p0 = [np.log(80.0), np.log(5000.0)] + [w0, t0, -20.0] * nn
            lo = [np.log(5), np.log(1000)] + [0.0, 0.005, -80] * nn
            hi = [np.log(2000), np.log(20000)] + [0.5, 3.0, 20] * nn
            r = least_squares(lambda p: model(p) - data[:, 3], p0, bounds=(lo, hi))
            if best is None or r.cost < best.cost:
                best = r
    p = best.x
    rms = np.sqrt(np.mean(best.fun ** 2))
    print(f"LP order {order}: rms error {rms:.2f} dB over {len(data)} partials")
    print(f"  shared: HP fc {np.exp(p[0]):.0f} Hz, LP fc {np.exp(p[1]):.0f} Hz")
    for i, f0 in enumerate(f0s):
        w, tau, g = p[2 + 3 * i: 5 + 3 * i]
        T = 1e6 / f0
        print(f"  note {f0:8.2f} Hz: pulse w = {w:.3f} T ({w*T:.0f} us), tau = {tau:.3f} T ({tau*T:.0f} us), T/tau = {1/tau:.1f}, gain {g:.1f} dB")
    print("  residuals (note,k: meas/err):",
          " ".join(f"{int(i)},{int(k)}:{m:.0f}/{e:+.0f}" for (i, k, _, m), e in zip(data, best.fun)))


if __name__ == "__main__":
    main()
