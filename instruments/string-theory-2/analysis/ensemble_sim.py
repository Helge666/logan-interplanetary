"""Additive simulation of the Logan triple-BBD ensemble on a C3-E3-G3 sawtooth chord, compared
with the recording by the same modulation metrics as modulation.py.

Each line i: D_i(t) = D0 + a_s*sin(2 pi f_s t + phi_i) + a_f*sin(2 pi f_f t + phi_i),
phi_i = 0, 120, 240 deg. Output = sum of lines (+ optional dry).

Usage: python3 -I ensemble_sim.py a_s_ms a_f_ms dry_gain [lines] [out.wav]
"""
import sys

import numpy as np
from scipy.io import wavfile

sys.path.insert(0, ".")
from modulation import mod_spectrum, track  # noqa: E402

SR = 44100
F0S = [130.81, 164.81, 196.00]
FS, FF = 0.62, 5.92


def synth(a_s, a_f, dry, lines=3, dur=3.2, d0=0.002):
    t = np.arange(int(dur * SR)) / SR
    phases = [2 * np.pi * i / 3 for i in range(lines)] if lines > 1 else [0.0]
    D = [d0 + a_s * np.sin(2 * np.pi * FS * t + p) + a_f * np.sin(2 * np.pi * FF * t + p) for p in phases]
    y = np.zeros_like(t)
    rng = np.random.default_rng(1)
    for f0 in F0S:
        ph0 = rng.uniform(0, 2 * np.pi)
        k = 1
        while k * f0 < 8000:
            f = k * f0
            amp = 1.0 / k
            for Di in D:
                y += amp * np.cos(2 * np.pi * f * (t - Di) + k * ph0)
            if dry:
                y += dry * amp * np.cos(2 * np.pi * f * t + k * ph0)
            k += 1
    return y / np.abs(y).max() * 0.5


def metrics(x, parts):
    out = []
    for fc in parts:
        bw = min(12.0, fc * 0.08)
        fi, am = track(x, SR, fc, bw)
        dec, k = SR // 200, int(SR * 0.01)
        cents = 1200 * np.log2(np.convolve(fi, np.ones(k) / k, "same")[::dec] / fc)[40:-40]
        adb = 20 * np.log10(np.convolve(am, np.ones(k) / k, "same")[::dec] + 1e-9)[40:-40]
        out.append((fc, np.std(cents), np.std(adb)))
    return out


def main():
    a_s, a_f, dry = float(sys.argv[1]) / 1000, float(sys.argv[2]) / 1000, float(sys.argv[3])
    lines = int(sys.argv[4]) if len(sys.argv) > 4 else 3
    y = synth(a_s, a_f, dry, lines)
    if len(sys.argv) > 5:
        wavfile.write(sys.argv[5], SR, (y * 32767).astype(np.int16))
    for fc, pc, ad in metrics(y, [130.81, 261.63, 523.25, 1046.5, 2093.0]):
        print(f"  sim {fc:7.1f} Hz: pitch RMS {pc:6.2f} c   AM RMS {ad:4.1f} dB")


if __name__ == "__main__":
    main()
