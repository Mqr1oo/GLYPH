"""Cuts every part out of the all-parts photo (transparent background).
    python tools/split_parts.py src/p01_0.png work/parts
"""
import os
import sys

import numpy as np
from PIL import Image, ImageFilter

src, dst = sys.argv[1], sys.argv[2]
GROW = int(sys.argv[3]) if len(sys.argv) > 3 else 9
os.makedirs(dst, exist_ok=True)
a = np.array(Image.open(src).convert('RGBA'))
mask = Image.fromarray(((a[:, :, 3] > 40) * 255).astype('uint8'))
# join the bits of one part (thin wires, gaps in the cut-out)
mask = np.array(mask.filter(ImageFilter.MaxFilter(GROW)).filter(ImageFilter.MaxFilter(GROW))) > 0

# two-pass connected components with union-find, on rows of runs
H, W = mask.shape
parent = [0]


def find(i):
    while parent[i] != i:
        parent[i] = parent[parent[i]]
        i = parent[i]
    return i


label = np.zeros((H, W), np.int32)
prev_runs = []
for y in range(H):
    row = mask[y]
    edges = np.flatnonzero(np.diff(np.concatenate(([0], row.astype(np.int8), [0]))))
    runs = []
    for s, e in zip(edges[::2], edges[1::2]):
        lab = 0
        for ps, pe, pl in prev_runs:
            if ps < e and pe > s:
                if lab == 0:
                    lab = find(pl)
                else:
                    ra, rb = find(lab), find(pl)
                    if ra != rb:
                        parent[rb] = ra
                        lab = ra
        if lab == 0:
            lab = len(parent)
            parent.append(lab)
        label[y, s:e] = lab
        runs.append((s, e, lab))
    prev_runs = runs

roots = np.array([find(i) for i in range(len(parent))])
label = roots[label]
parts = []
for r in np.unique(label):
    if r == 0:
        continue
    ys, xs = np.nonzero(label == r)
    if len(ys) < 800:
        continue
    parts.append((ys.min(), xs.min(), ys.max() + 1, xs.max() + 1, r))
parts.sort()
for k, (y0, x0, y1, x1, r) in enumerate(parts):
    sub = a[y0:y1, x0:x1].copy()
    sub[label[y0:y1, x0:x1] != r, 3] = 0
    Image.fromarray(sub).save(os.path.join(dst, f'c{k:02d}.png'))
    print(k, x0, y0, x1 - x0, y1 - y0)
