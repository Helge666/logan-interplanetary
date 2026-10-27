"""Band-level comparison (1/3 octave) of several sections, recording vs. render.

Prints, per section, the level change relative to the first section, for recording and render.
That removes absolute level and isolates what each added register contributes.

Usage: python3 -I ab_bands.py rec.wav "t0-t1,t0-t1,..." render.wav "t0-t1,t0-t1,..."
"""
import sys

import numpy as np
from scipy.io import wavfile
from scipy.signal import welch

CENTERS = [125 * 2 ** (i / 3) for i in range(19)]  # 125 Hz .. 8 kHz


def bands(path, t0, t1):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64)
    if x.ndim > 1:
        x = x.mean(axis=1)
    f, p = welch(x[int(t0 * sr): int(t1 * sr)], sr, nperseg=8192)
    out = []
    for c in CENTERS:
        sel = (f >= c / 2 ** (1 / 6)) & (f < c * 2 ** (1 / 6))
        out.append(10 * np.log10(p[sel].sum() + 1e-30))
    return np.array(out)


def parse(spec):
    return [tuple(float(v) for v in w.split("-")) for w in spec.split(",")]


def main():
    rp, rw, sp, sw = sys.argv[1], parse(sys.argv[2]), sys.argv[3], parse(sys.argv[4])
    R = [bands(rp, *w) for w in rw]
    S = [bands(sp, *w) for w in sw]
    print("band Hz  " + " ".join(f"{c:6.0f}" for c in CENTERS))
    for i in range(1, len(R)):
        dr, ds = R[i] - R[0], S[i] - S[0]
        print(f"rec  S{i+1}-S1 " + " ".join(f"{v:6.1f}" for v in dr))
        print(f"rend S{i+1}-S1 " + " ".join(f"{v:6.1f}" for v in ds))
    # spectral shape of section 1, normalized at its maximum band
    print(f"rec  S1 shape " + " ".join(f"{v:6.1f}" for v in R[0] - R[0].max()))
    print(f"rend S1 shape " + " ".join(f"{v:6.1f}" for v in S[0] - S[0].max()))


if __name__ == "__main__":
    main()
