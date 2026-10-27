"""A/B comparison of per-note harmonic structure: recording vs. render.

For every chord note, harmonic levels are measured relative to the note's own fundamental
(so absolute level and drawbar setting drop out), then compared per harmonic and per band.

Usage: python3 -I ab_dry.py rec.wav rec_t0 rec_t1 "f0,f0,f0" render.wav ren_t0 ren_t1 "f0,f0,f0" [--fmax 8000]
"""
import sys

import numpy as np

sys.path.insert(0, ".")
from harmonics import fit, load, refine  # noqa: E402


def note_spectra(path, t0, t1, f0s, fmax):
    seg, sr = load(path, t0, t1)
    seg = seg[: int(sr * 1.5)]
    f0s = [refine(seg, sr, f) for f in f0s]
    parts, owner = [], []
    for i, f0 in enumerate(f0s):
        k = 1
        while k * f0 < fmax:
            parts.append(k * f0)
            owner.append((i, k))
            k += 1
    parts = np.array(parts)
    amp, _, _ = fit(seg, sr, parts)
    # keep only partials not within 2 Hz of another note's partial
    out = {}
    for j, (i, k) in enumerate(owner):
        clash = np.any((np.abs(parts - parts[j]) < 2.0) & (np.arange(len(parts)) != j))
        out[(i, k)] = (parts[j], 20 * np.log10(amp[j] + 1e-12), clash)
    return f0s, out


def main():
    args = sys.argv[1:]
    fmax = 8000.0
    if "--fmax" in args:
        i = args.index("--fmax"); fmax = float(args[i + 1]); del args[i:i + 2]
    rp, r0, r1, rf = args[0], float(args[1]), float(args[2]), [float(v) for v in args[3].split(",")]
    sp, s0, s1, sf = args[4], float(args[5]), float(args[6]), [float(v) for v in args[7].split(",")]
    rf, rec = note_spectra(rp, r0, r1, rf, fmax)
    sf, ren = note_spectra(sp, s0, s1, sf, fmax)
    print("rec f0:", [round(f, 3) for f in rf], " render f0:", [round(f, 3) for f in sf])
    diffs = []
    for i in range(len(rf)):
        h1r, h1s = rec[(i, 1)][1], ren[(i, 1)][1]
        line = []
        k = 1
        while (i, k) in rec and (i, k) in ren:
            f, lr, cr = rec[(i, k)]
            _, ls, cs = ren[(i, k)]
            d = (ls - h1s) - (lr - h1r)
            if not (cr or cs) and lr - h1r > -70:
                diffs.append((f, d, k, i))
                line.append(f"h{k}:{lr - h1r:+.0f}/{ls - h1s:+.0f}")
            k += 1
        print(f"note {i} (rec/render rel. h1, dB): " + " ".join(line[:20]))
    d = np.array([(f, x) for f, x, _, _ in diffs])
    print("\nrender minus recording, by band (median / mean dB):")
    for lo, hi in [(0, 600), (600, 1200), (1200, 2000), (2000, 3000), (3000, 4000), (4000, 5000),
                   (5000, 6500), (6500, 8000)]:
        sel = (d[:, 0] >= lo) & (d[:, 0] < hi)
        if sel.any():
            print(f"  {lo:5d}-{hi:<5d} n={sel.sum():2d}  {np.median(d[sel, 1]):+6.1f} / {np.mean(d[sel, 1]):+6.1f}")
    print(f"overall RMS difference: {np.sqrt(np.mean(d[:, 1] ** 2)):.2f} dB over {len(d)} partials")


if __name__ == "__main__":
    main()
