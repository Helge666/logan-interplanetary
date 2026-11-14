"""A/B of the five modes: Kebu's Cello_w_ensemble_variations vs. renders of the same chord.

Compares, per mode, (a) the 1/3-octave band levels relative to ACC and (b) the pitch-modulation
RMS of five partials (O, SOLO, ORCH, ORGAN), using the same analysis as for the recording.

Usage: python3 -I ab_modes.py <render_dir>   (expects mode_O.wav, mode_ACC.wav, ... in render_dir)
"""
import sys

import numpy as np

sys.path.insert(0, ".")
from ab_bands import CENTERS, bands  # noqa: E402
from modulation import track  # noqa: E402
from scipy.io import wavfile  # noqa: E402

REC = "../../../../research/string-theory-2/audio/Cello_w_ensemble_variations.wav"
SEGS = {"O": (1.0, 4.2), "ACC": (6.4, 9.6), "SOLO": (11.4, 14.8), "ORCH": (16.6, 20.3), "ORGAN": (22.4, 26.4)}
PARTS_REC = [130.81, 261.63, 523.25, 1046.5, 2093.0]


def pitch_rms(path, t0, t1, parts):
    sr, x = wavfile.read(path)
    x = x.astype(np.float64)
    x = x.mean(axis=1) if x.ndim > 1 else x
    out = []
    for fc in parts:
        fi, _ = track(x, sr, fc, min(12.0, fc * 0.08))
        s, e = int(t0 * sr), int(t1 * sr)
        k = int(sr * 0.01)
        c = 1200 * np.log2(np.convolve(fi[s:e], np.ones(k) / k, "same")[:: sr // 200] / fc)[40:-40]
        out.append(np.std(c))
    return np.array(out)


def main():
    rdir = sys.argv[1]
    R = {m: bands(REC, *w) for m, w in SEGS.items()}
    S = {m: bands(f"{rdir}/mode_{m}.wav", 0.8, 3.8) for m in SEGS}
    print("band Hz         " + " ".join(f"{c:6.0f}" for c in CENTERS))
    for m in ("O", "SOLO", "ORCH", "ORGAN"):
        dr, ds = R[m] - R["ACC"], S[m] - S["ACC"]
        print(f"{m:5s}-ACC rec   " + " ".join(f"{v:6.1f}" for v in dr))
        print(f"{m:5s}-ACC rend  " + " ".join(f"{v:6.1f}" for v in ds))
        sel = slice(3, 18)  # 250 Hz .. 6.3 kHz
        print(f"      diff rms {np.sqrt(np.mean((ds - dr)[sel] ** 2)):.2f} dB, mean {np.mean((ds - dr)[sel]):+.2f} dB")
    print("\npitch RMS (cent) at", PARTS_REC)
    f0 = 130.81 / 130.81
    for m in ("O", "SOLO", "ORCH", "ORGAN", "ACC"):
        pr = pitch_rms(REC, *SEGS[m], PARTS_REC)
        ps = pitch_rms(f"{rdir}/mode_{m}.wav", 0.8, 3.8, [p * f0 for p in PARTS_REC])
        print(f"  {m:5s} rec  " + " ".join(f"{v:6.2f}" for v in pr) + "   render " + " ".join(f"{v:6.2f}" for v in ps))


if __name__ == "__main__":
    main()
