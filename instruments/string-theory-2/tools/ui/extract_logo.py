"""Extracts the ink of a logo layer exported from Affinity and places it in the GUI's reference frame.

Input: a transparent PNG of the whole photo document (any size, same framing as the GUI photo) that holds
only the logo, possibly on a patch of panel background. The patch is not used (its colour grading differs
from the GUI photo); only the dark ink is kept: alpha from the darkness against the local background.
Output: a cropped RGBA PNG (constant ink colour) and its rectangle in the 2048 x 759 frame, for ui/plugin.js.

Usage: python extract_logo.py <logo_layer.png> <out.png> [dy]
       dy: vertical correction in frame pixels (registration of the document against the GUI photo).
Needs: pillow, numpy, scipy.
"""
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

FRAME_W, FRAME_H = 2048, 759


def main(src, dst, dy=0.0):
    layer = Image.open(src).convert("RGBA")
    w, h = layer.size
    rgba = np.asarray(layer).astype(np.float64)
    alpha = rgba[..., 3] / 255.0
    lum = rgba[..., :3].mean(axis=2)

    ys, xs = np.where(alpha > 0.03)
    x0, y0, x1, y1 = xs.min(), ys.min(), xs.max() + 1, ys.max() + 1
    lum, alpha = lum[y0:y1, x0:x1], alpha[y0:y1, x0:x1]
    rgb = rgba[y0:y1, x0:x1, :3]

    # Local background (bright panel) and ink level.
    background = ndimage.percentile_filter(lum, 90, size=41)
    ink_level = np.percentile(lum[alpha > 0.5], 3)
    ink = np.clip((background - lum) / np.maximum(background - ink_level, 1.0), 0.0, 1.0) * alpha
    ink[ink < 0.08] = 0.0  # panel texture is not ink
    colour = np.median(rgb[ink > 0.9], axis=0)

    out = np.zeros(ink.shape + (4,), np.uint8)
    out[..., :3] = colour.round().astype(np.uint8)
    out[..., 3] = (ink * 255).round().astype(np.uint8)
    rows, cols = np.where(out[..., 3] > 0)
    out = out[rows.min():rows.max() + 1, cols.min():cols.max() + 1]
    Image.fromarray(out, "RGBA").save(dst, optimize=True)

    sx, sy = FRAME_W / w, FRAME_H / h
    fx, fy = (x0 + cols.min()) * sx, (y0 + rows.min()) * sy + dy
    print(f"rect: x={fx:.2f} y={fy:.2f} width={out.shape[1] * sx:.2f} height={out.shape[0] * sy:.2f}; ink colour {colour.round()}")


if __name__ == "__main__":
    main(sys.argv[1], sys.argv[2], float(sys.argv[3]) if len(sys.argv) > 3 else 0.0)
