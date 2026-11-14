"""Fit the per-line centre delays of the three BBD lines from Kebu's O segment.

For a partial at frequency f the carrier of the sum of three phase-modulated lines is
    C(f) = sum_i J0(2 pi f a_s) J0(2 pi f a_f) exp(-j 2 pi f D_i)
so (O carrier level) - (ACC level) = 20 log10 |C(f)| / 3 + smooth filter difference.
The ACC segment (dry, same chord) is the reference. A quadratic in log f absorbs the filters.

Usage: python3 -I fit_line_delays.py
"""
import sys

import numpy as np
from scipy.special import j0

sys.path.insert(0, ".")
from orch_partials import partials  # noqa: E402

REC = "../../../../research/string-theory-2/audio/Cello_w_ensemble_variations.wav"
F0S = [130.81, 164.66, 195.84]
A_S, A_F = 0.71e-3, 0.31e-3


def unique(res, fmax):
    f, l, own = res
    return {(o[0][0], o[0][1]): (fr, lv) for fr, lv, o in zip(f, l, own) if len(o) == 1 and fr < fmax}


def main():
    fmax = 3000.0
    acc = unique(partials(REC, 6.6, 9.6, F0S), fmax)
    for seg_name, (t0, t1), depth in (("O", (1.2, 4.2), 1.0), ("ORGAN", (22.6, 25.6), None)):
        o = unique(partials(REC, t0, t1, F0S), fmax)
        keys = [k for k in o if k in acc]
        f = np.array([o[k][0] for k in keys])
        d = np.array([o[k][1] - acc[k][1] for k in keys])
        lf = np.log(f / 500.0)
        X = np.stack([np.ones_like(lf), lf, lf ** 2], axis=1)
        best = None
        scales = [(1.0, 1.0)] if depth else [(s, q) for s in (0.5, 0.6, 0.7, 0.8) for q in (0.1, 0.25, 0.4)]
        for ss, fs in scales:
            amp = np.abs(j0(2 * np.pi * f * A_S * ss) * j0(2 * np.pi * f * A_F * fs))
            for d1 in np.arange(-1.0e-3, 1.0e-3 + 1e-9, 2e-5):
                for d2 in np.arange(-1.0e-3, 1.0e-3 + 1e-9, 2e-5):
                    c = amp * np.abs(1 + np.exp(-2j * np.pi * f * d1) + np.exp(-2j * np.pi * f * d2)) / 3
                    m = 20 * np.log10(c + 1e-4)
                    coef, *_ = np.linalg.lstsq(X, d - m, rcond=None)
                    e = np.sqrt(np.mean((m + X @ coef - d) ** 2))
                    if best is None or e < best[0]:
                        best = (e, d1, d2, ss, fs)
        # reference: identical centre delays
        amp = np.abs(j0(2 * np.pi * f * A_S * best[3]) * j0(2 * np.pi * f * A_F * best[4]))
        m0 = 20 * np.log10(amp + 1e-4)
        coef, *_ = np.linalg.lstsq(X, d - m0, rcond=None)
        e0 = np.sqrt(np.mean((m0 + X @ coef - d) ** 2))
        print(f"{seg_name}: {len(f)} partials; equal delays rms {e0:.1f} dB; best rms {best[0]:.1f} dB with "
              f"line offsets {best[1]*1e3:+.2f} ms / {best[2]*1e3:+.2f} ms (depth scale slow {best[3]}, fast {best[4]})")


if __name__ == "__main__":
    main()
