"""Envelope analysis per note event: attack (10-90 %, shape) and release (decay rate, shape).

Events are delimited by onsets (rise of > 12 dB within 50 ms from below floor + thr);
each event runs until the next onset. A PNG of the dB envelope is written next to the input.

Usage: python3 -I envelopes.py file.wav [threshold_db_above_floor]
"""
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw
from scipy.io import wavfile
from scipy.signal import butter, hilbert, sosfiltfilt


def envelope_db(x, sr):
    sos = butter(4, [40, 6000], "bandpass", fs=sr, output="sos")
    env = np.abs(hilbert(sosfiltfilt(sos, x)))
    k = int(0.005 * sr)
    env = np.convolve(env, np.ones(k) / k, "same")[:: sr // 1000]
    return 20 * np.log10(env + 1e-9)


def plot(db, path, floor):
    w, h = len(db) // 5, 300
    img = Image.new("L", (w, h), 255)
    d = ImageDraw.Draw(img)
    top = db.max() + 3
    y = lambda v: int((top - v) / 80 * h)
    for g in range(0, 80, 10):
        d.line([(0, y(top - g)), (w, y(top - g))], fill=200)
    for s in range(0, len(db) // 1000 + 1):
        d.line([(s * 200, 0), (s * 200, h)], fill=200)
    pts = [(i, y(v)) for i, v in enumerate(db[::5])]
    d.line(pts, fill=0)
    img.save(path)


def main():
    path = sys.argv[1]
    thr = float(sys.argv[2]) if len(sys.argv) > 2 else 15.0
    sr, x = wavfile.read(path)
    x = x.astype(np.float64).mean(axis=1) / 32768.0
    db = envelope_db(x, sr)
    floor = np.percentile(db, 5)
    plot(db, Path(path).with_suffix(".env.png"), floor)
    print(f"floor {floor:.1f} dB (plot: 1 px = 5 ms, grid 1 s / 10 dB)")
    onsets = []
    for i in range(50, len(db)):
        if db[i] > floor + thr and db[i - 50] < db[i] - 12 and (not onsets or i - onsets[-1] > 150):
            # walk back to the start of the rise
            j = i
            while j > 0 and db[j - 1] < db[j] and db[j - 1] > floor + 2:
                j -= 1
            onsets.append(j)
    onsets.append(len(db))
    for a0, nxt in zip(onsets[:-1], onsets[1:]):
        ev = db[a0:nxt]
        pk = int(np.argmax(ev))
        peak = ev[pk]
        lin = 10 ** ((ev[: pk + 1] - peak) / 20)
        t10, t50, t90 = (int(np.argmax(lin >= q)) for q in (0.1, 0.5, 0.9))
        shape = (t50 - t10) / max(t90 - t10, 1)
        # release: last sample within 1.5 dB of the peak region, then until floor + 6 or next onset
        r0 = pk + int(np.nonzero(ev[pk:] > peak - 1.5)[0].max())
        rel = ev[r0:]
        stop = int(np.argmax(rel < floor + 6)) if np.any(rel < floor + 6) else len(rel)
        rel = rel[:stop]
        txt = ""
        if len(rel) > 30:
            tt = np.arange(len(rel)) / 1000.0
            p = np.polyfit(tt, rel, 1)
            err_exp = np.sqrt(np.mean((np.polyval(p, tt) - rel) ** 2))
            amp = 10 ** (rel / 20)
            q = np.polyfit(tt, amp, 1)
            err_lin = np.sqrt(np.mean((20 * np.log10(np.clip(np.polyval(q, tt), 1e-7, None)) - rel) ** 2))
            tau = -20 / np.log(10) / p[0] if p[0] < 0 else float("inf")
            txt = (f"release {len(rel)} ms, {p[0]:7.1f} dB/s (tau {tau*1000:6.0f} ms) "
                   f"err exp {err_exp:4.1f} / lin {err_lin:4.1f} dB")
        hold = (r0 - pk) / 1000
        print(f"{a0/1000:6.2f}s peak {peak:6.1f} dB  attack10-90 {t90-t10:5d} ms  t50@{shape:.2f} "
              f"(lin .50 / RC .32 / exp-in-dB ~.1)  hold {hold:5.2f}s  {txt}")


if __name__ == "__main__":
    main()
