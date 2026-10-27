"""Partial-by-partial comparison of a chord segment: recording vs. render.

Fits every harmonic of the given chord notes (shared partials merged), normalizes each signal to its
strongest partial and lists the differences. Partials that the render has too loud are flagged.

Usage: python3 -I orch_partials.py rec.wav t0 t1 "f0,f0,f0" render.wav t0 t1 "f0,f0,f0"
"""
import sys

import numpy as np

sys.path.insert(0, ".")
from harmonics import fit, load  # noqa: E402

NAMES = "CEG"


def partials(path, t0, t1, f0s, fmax=7000.0):
    seg, sr = load(path, t0, t1)
    seg = seg[: int(sr * 2.0)]
    freqs, owners = [], []
    for i, f0 in enumerate(f0s):
        k = 1
        while k * f0 < fmax:
            f = k * f0
            hit = [j for j, g in enumerate(freqs) if abs(f - g) < 2.0]
            if hit:
                owners[hit[0]].append((i, k))
            else:
                freqs.append(f)
                owners.append([(i, k)])
            k += 1
    order = np.argsort(freqs)
    freqs = np.array(freqs)[order]
    owners = [owners[j] for j in order]
    amp, _, _ = fit(seg, sr, freqs)
    return freqs, 20 * np.log10(amp + 1e-12), owners


def main():
    a = sys.argv[1:]
    rec = partials(a[0], float(a[1]), float(a[2]), [float(v) for v in a[3].split(",")])
    ren = partials(a[4], float(a[5]), float(a[6]), [float(v) for v in a[7].split(",")])
    r = rec[1] - rec[1].max()
    s = ren[1] - ren[1].max()
    print("   freq    rec   rend   diff  partial (note+harmonic)")
    for f, x, y, ow in zip(rec[0], r, s, rec[2]):
        lab = " ".join(f"{NAMES[i]}{k}" for i, k in ow)
        flag = "  <== render too loud" if y - x > 4 else ("  (render too soft)" if y - x < -6 else "")
        print(f"{f:7.1f} {x:6.1f} {y:6.1f} {y - x:+6.1f}  {lab}{flag}")


if __name__ == "__main__":
    main()
