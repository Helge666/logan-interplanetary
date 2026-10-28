"""Removes the printed control labels from the GUI background photo.

The labels (button names, Attack/Sustain, BASS/TREBLE, register names) are redrawn as vector text by
ui/plugin.js, so they stay sharp at every editor size. Each label rectangle is filled with the harmonic
(Laplace) interpolation of its border, or on the black strip row by row between its left and right border (the
strip's top edge runs through the lettering, and its vertical profile must survive). The photo's grain is added
back. Both logos go as well; they are replaced by Helge's "LOGAN Interplanetary" and "STRONG MELODY II" layers
(see extract_logo.py).

Usage: python retouch_labels.py <GUI 02 instrument-background.png> <ui/gui/assets/instrument-plain.png>
Needs: pillow, numpy, scipy.
"""
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

# Rectangles (x0, y0, x1, y1) in the 2048 x 759 reference frame, exclusive end. Measured on the GUI 02
# background; they must enclose the lettering and the printed lines next to it, and nothing else.
ROWS, HARMONIC = "rows", "harmonic"
RECTS = [
    ((184, 278, 486, 295), ROWS),        # O, ACC., SOLO, ORCH., ORGAN, PITCH, IMPED.
    ((689, 278, 833, 294), ROWS),        # bass Attack with lines
    ((916, 278, 1062, 295), ROWS),       # bass Sustain
    ((1343, 278, 1488, 294), ROWS),      # treble Attack
    ((1568, 278, 1714, 295), ROWS),      # treble Sustain
    ((121, 363, 186, 376), HARMONIC),    # EXTRA BASS
    ((146, 378, 350, 389), HARMONIC),    # BASS header with lines
    ((393, 378, 494, 389), HARMONIC),    # TREBLE header with lines
    ((105, 529, 490, 545), HARMONIC),    # PERC. BASS CELLO VIOLA VIOLIN CELLO VIOLA VIOLIN
    ((84, 551, 289, 576), HARMONIC),     # HOHNER International (above the frame line at y 578)
    ((340, 554, 495, 575), HARMONIC),    # STRING MELODY II
]


def harmonic_fill(img, rect, iterations=600):
    x0, y0, x1, y1 = rect
    # Work on the rectangle plus a one-pixel frame that holds the boundary values.
    block = img[y0 - 1:y1 + 1, x0 - 1:x1 + 1].copy()
    h, w = block.shape[:2]
    inner = np.zeros((h, w), bool)
    inner[1:-1, 1:-1] = True
    # Start from a bilinear blend of the frame (fast convergence), then relax.
    top, bottom = block[0], block[-1]
    left, right = block[:, 0], block[:, -1]
    ty = np.linspace(0, 1, h)[:, None, None]
    tx = np.linspace(0, 1, w)[None, :, None]
    guess = 0.5 * ((1 - ty) * top[None] + ty * bottom[None]) + 0.5 * ((1 - tx) * left[:, None] + tx * right[:, None])
    block[inner] = guess[inner]
    for _ in range(iterations):
        avg = 0.25 * (block[:-2, 1:-1] + block[2:, 1:-1] + block[1:-1, :-2] + block[1:-1, 2:])
        block[1:-1, 1:-1] = avg
    return block[1:-1, 1:-1]


def row_fill(img, rect):
    x0, y0, x1, y1 = rect
    left, right = img[y0:y1, x0 - 1], img[y0:y1, x1]
    t = np.linspace(0, 1, x1 - x0 + 2)[1:-1][None, :, None]
    return (1 - t) * left[:, None] + t * right[:, None]


def grain(img, rect, rng):
    """Noise with the standard deviation of the photo's fine texture in a ring around the rectangle."""
    x0, y0, x1, y1 = rect
    m = 6
    ring = img[max(y0 - m, 0):y1 + m, max(x0 - m, 0):x1 + m].copy()
    mask = np.ones(ring.shape[:2], bool)
    mask[m:m + (y1 - y0), m:m + (x1 - x0)] = False
    smooth = ndimage.uniform_filter(ring, size=(3, 3, 1))
    residual = (ring - smooth)[mask].mean(axis=1)
    # Robust (MAD) estimate: slots, ticks and edges in the ring must not count as grain.
    sd = min(1.4826 * np.median(np.abs(residual - np.median(residual))), 4.0)
    return rng.normal(0.0, 1.0, (y1 - y0, x1 - x0, 1)) * sd


def main(src, dst):
    image = Image.open(src).convert("RGBA")
    rgba = np.asarray(image).astype(np.float64)
    rgb = rgba[..., :3].copy()
    rng = np.random.default_rng(1976)
    for rect, mode in RECTS:
        x0, y0, x1, y1 = rect
        filled = row_fill(rgb, rect) if mode == ROWS else harmonic_fill(rgb, rect)
        rgb[y0:y1, x0:x1] = filled + grain(rgb, rect, rng)
    rgba[..., :3] = np.clip(rgb, 0, 255)
    Image.fromarray(rgba.round().astype(np.uint8), "RGBA").save(dst, optimize=True)


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2])
