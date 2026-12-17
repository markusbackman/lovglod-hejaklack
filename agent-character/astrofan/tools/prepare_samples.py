#!/usr/bin/env python3
"""Turn the cleaned, painted figure into a dense point set the sprite renderer draws.

Input is the paint cache that build.py writes (build/paint_<hash>.npz: vertices,
triangles and one paint label per triangle, at the 1.7x paint scale). The
simplification happens here:

* the base disc goes (everything below the top of the disc);
* the painted face goes: the yellow eyes and white mouth on the visor are
  repainted black, because the renderer draws a face that can blink and change
  expression instead;
* normals are smoothed hard, so the scarf knit, shoe treads and suit ribbing
  don't show as noise at 240 pixels; only the big shapes and the four paint
  colours remain.

Every triangle is then covered with points no further apart than SPACING (a
regular barycentric grid, so there are no random gaps), each carrying its paint
label and smoothed normal. The renderer z-buffers these points.
"""
from pathlib import Path

import numpy as np
import scipy.sparse as sp

CHARACTER = Path(__file__).resolve().parents[1]
PROJECT = CHARACTER.parents[1]
OUTPUT = CHARACTER / "build/samples.npz"

GREEN, YELLOW, BLACK, WHITE = 0, 1, 2, 3
VISOR = 4  # black visor surface, which carries the drawn face
DISC_TOP = 15.75         # model units; the disc's top face and chamfer end at z = 15.6
SPACING = 0.2            # model units between points; under a third of a cell pixel
NORMAL_SMOOTHING = 40    # neighbour-averaging passes over the vertex normals
# The visor is a sphere; fitted by fit_visor() and kept here so renders don't move
# if the paint cache is rebuilt.
VISOR_CENTER = np.array([49.27, -42.61, 87.63])
VISOR_RADIUS = 36.0


def paint_cache():
    caches = sorted((PROJECT / "build").glob("paint_*.npz"))
    if len(caches) != 1:
        raise SystemExit("Run build.py first: it writes exactly one build/paint_<hash>.npz.")
    return caches[0]


def visor_triangles(C, L):
    """Black or face-paint triangles on the front of the visor sphere."""
    offset = C - VISOR_CENTER
    distance = np.abs(np.linalg.norm(offset, axis=1) - VISOR_RADIUS)
    direction = offset / np.linalg.norm(offset, axis=1)[:, None]
    # Within 58 degrees of straight ahead (-y), which is inside the helmet rim.
    front = -direction[:, 1] > np.cos(np.radians(58))
    return front & (distance < 2.5) & (L != GREEN)


def smoothed_normals(V, T):
    P = V[T]
    face = np.cross(P[:, 1] - P[:, 0], P[:, 2] - P[:, 0])  # area-weighted
    normals = np.zeros_like(V)
    for corner in range(3):
        np.add.at(normals, T[:, corner], face)
    rows = np.concatenate([T[:, 0], T[:, 1], T[:, 2], T[:, 1], T[:, 2], T[:, 0]])
    cols = np.concatenate([T[:, 1], T[:, 2], T[:, 0], T[:, 0], T[:, 1], T[:, 2]])
    adjacency = sp.csr_matrix((np.ones(len(rows)), (rows, cols)), shape=(len(V), len(V)))
    adjacency.data[:] = 1.0
    adjacency = adjacency + sp.identity(len(V), format="csr")
    adjacency = sp.diags(1.0 / np.asarray(adjacency.sum(1)).ravel()) @ adjacency
    for _ in range(NORMAL_SMOOTHING):
        normals = adjacency @ normals
    return normals / np.maximum(np.linalg.norm(normals, axis=1)[:, None], 1e-9)


def barycentric_grid(m):
    """Centroids of the m*m sub-triangles of a triangle, as barycentric weights."""
    points = []
    for i in range(m):
        for j in range(m - i):
            points.append((i + 1 / 3, j + 1 / 3))          # upright sub-triangle
            if i + j < m - 1:
                points.append((i + 2 / 3, j + 2 / 3))      # inverted sub-triangle
    a = np.array(points) / m
    return np.c_[1 - a.sum(1), a]


def bottom_cap(points):
    """A flat floor where the disc was cut off, so looking up shows no hole."""
    from scipy import ndimage
    slab = points[points[:, 2] < DISC_TOP + 1.5]
    # A margin around the outline: closing treats the grid edge as empty.
    margin = 20
    low = slab[:, :2].min(0) - margin * SPACING
    cells = np.floor((slab[:, :2] - low) / SPACING).astype(int)
    grid = np.zeros(cells.max(0) + margin + 1, bool)
    grid[cells[:, 0], cells[:, 1]] = True
    grid = ndimage.binary_fill_holes(ndimage.binary_closing(grid, iterations=15))
    xy = (np.argwhere(grid) + 0.5) * SPACING + low
    return np.c_[xy, np.full(len(xy), DISC_TOP + 0.05)]


def main():
    data = np.load(paint_cache())
    V, T, L = data["V"], data["T"], data["L"].astype(np.uint8)
    C = V[T].mean(1)
    keep = C[:, 2] > DISC_TOP
    visor = visor_triangles(C, L) & keep
    face = visor & (L != BLACK)
    print(f"Dropped {np.count_nonzero(~keep):,} disc triangles; repainted {np.count_nonzero(face):,} "
          f"face triangles; {np.count_nonzero(visor):,} visor triangles")
    L = L.copy()
    L[visor] = VISOR
    normals = smoothed_normals(V, T)
    T, L = T[keep], L[keep]

    P = V[T]
    longest = np.max(np.linalg.norm(P - np.roll(P, 1, axis=1), axis=2), axis=1)
    divisions = np.maximum(1, np.ceil(longest / SPACING)).astype(int)
    positions, sample_normals, labels = [], [], []
    for m in np.unique(divisions):
        chosen = np.nonzero(divisions == m)[0]
        weights = barycentric_grid(int(m))                   # (k, 3)
        corners = P[chosen]                                  # (n, 3, 3)
        positions.append(np.einsum("kc,ncd->nkd", weights, corners).reshape(-1, 3))
        corner_normals = normals[T[chosen]]
        sample_normals.append(np.einsum("kc,ncd->nkd", weights, corner_normals).reshape(-1, 3))
        labels.append(np.repeat(L[chosen], len(weights)))
    cap = bottom_cap(np.concatenate(positions))
    positions.append(cap)
    sample_normals.append(np.tile([0.0, 0.0, -1.0], (len(cap), 1)))
    labels.append(np.full(len(cap), GREEN, np.uint8))
    positions = np.concatenate(positions).astype(np.float32)
    sample_normals = np.concatenate(sample_normals)
    sample_normals = (sample_normals / np.linalg.norm(sample_normals, axis=1)[:, None]).astype(np.float32)
    labels = np.concatenate(labels)
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    np.savez(OUTPUT, position=positions, normal=sample_normals, label=labels)
    print(f"{len(positions):,} samples -> {OUTPUT}")


if __name__ == "__main__":
    main()
