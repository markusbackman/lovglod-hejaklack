"""Smooth the Bambu paint so colour borders are clean lines instead of baked-in texture noise.

Each filament becomes a 0/1 field on the vertices. Heat diffusion along the surface (an implicit
step with the cotangent Laplacian, so the result is in millimetres and doesn't depend on
triangle size) blurs every field by about `sigma` mm. Each triangle then takes the
filament with the highest blurred value. That straightens jagged borders, rounds off corners
smaller than about sigma, and removes speckle. Any patch of one colour still smaller than
`min_island` mm² is absorbed by the colour around it.
"""
import numpy as np
import scipy.sparse as sp
from scipy.sparse.csgraph import connected_components
from scipy.sparse.linalg import cg
import pyamg


def heat_solve(V, T, sigma, B):
    """Solve (M + t L) X = M B for every column of B: one implicit heat step, kernel ~sigma mm.
    Multigrid-preconditioned CG, solved to 1e-8 so the result doesn't depend on solver noise."""
    A = face_areas(V, T)
    mass = np.bincount(T.ravel(), weights=np.repeat(A, 3), minlength=len(V)) / 3 + 1e-12
    K = (sp.diags(mass) + sigma ** 2 / 2 * cotan_laplacian(V, T)).tocsr()
    ml = pyamg.smoothed_aggregation_solver(K, symmetry="symmetric")
    B = np.atleast_2d(B.T).T
    X = np.empty_like(B, dtype=float)
    for j in range(B.shape[1]):
        res = []
        X[:, j] = ml.solve(mass * B[:, j], x0=B[:, j].astype(float), tol=1e-8, accel="cg", residuals=res, maxiter=500)
        if res[-1] / res[0] > 1e-6:
            raise RuntimeError(f"heat solve did not converge ({res[-1] / res[0]:.1e})")
    return X


def cotan_laplacian(V, T):
    L = sp.csr_matrix((len(V), len(V)))
    rows, cols, vals = [], [], []
    for i in range(3):
        a, b, c = T[:, i], T[:, (i + 1) % 3], T[:, (i + 2) % 3]
        u, w = V[b] - V[a], V[c] - V[a]
        cot = np.einsum("ij,ij->i", u, w) / np.maximum(np.linalg.norm(np.cross(u, w), axis=1), 1e-12)
        cot = np.clip(cot, 1e-3, 10) * 0.5  # edge b-c lies opposite a; kept positive so K is SPD
        rows += [b, c]; cols += [c, b]; vals += [cot, cot]
    W = sp.csr_matrix((np.concatenate(vals), (np.concatenate(rows), np.concatenate(cols))), shape=(len(V), len(V)))
    return sp.diags(np.asarray(W.sum(1)).ravel()) - W


def face_areas(V, T):
    return 0.5 * np.linalg.norm(np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]]), axis=1)


def face_adjacency(T):
    """Faces that share an edge, as a sparse matrix."""
    e = np.sort(np.concatenate([T[:, [0, 1]], T[:, [1, 2]], T[:, [2, 0]]]), axis=1)
    f = np.tile(np.arange(len(T)), 3)
    key = e[:, 0].astype(np.int64) * (T.max() + 1) + e[:, 1]
    order = np.argsort(key, kind="stable")
    k = key[order]
    same = k[1:] == k[:-1]
    a, b = f[order][:-1][same], f[order][1:][same]
    n = len(T)
    return sp.csr_matrix((np.ones(2 * len(a)), (np.r_[a, b], np.r_[b, a])), shape=(n, n))


def label_fields(V, T, labels, n_labels, sigma):
    """Per-vertex share of each label, blurred along the surface by ~sigma mm."""
    A = face_areas(V, T)
    # vertex fields: area-weighted share of each label among incident faces
    I = sp.csr_matrix((np.repeat(A, 3), (T.ravel(), np.repeat(np.arange(len(T)), 3))), shape=(len(V), len(T)))
    onehot = sp.csr_matrix((np.ones(len(T)), (np.arange(len(T)), labels)), shape=(len(T), n_labels))
    mass = np.asarray(I.sum(1)).ravel() / 3 + 1e-12
    X0 = (I @ onehot).toarray() / (3 * mass[:, None])

    return heat_solve(V, T, sigma, X0)


def smooth_labels(V, T, labels, n_labels, sigma=1.0, min_island=4.0, keep=()):
    """labels: per-triangle int. keep: labels left untouched (their triangles stay as they are)."""
    A = face_areas(V, T)
    X = label_fields(V, T, labels, n_labels, sigma)
    new = X[T].mean(1).argmax(1)
    for k in keep:
        new[labels == k] = k
    new = absorb_islands(T, A, new, min_island, keep)
    return new


def absorb_islands(T, A, labels, min_area, keep=()):
    adj = face_adjacency(T).tocoo()
    for _ in range(5):
        same = labels[adj.row] == labels[adj.col]
        G = sp.csr_matrix((np.ones(same.sum()), (adj.row[same], adj.col[same])), shape=(len(T), len(T)))
        n, comp = connected_components(G, directed=False)
        area = np.bincount(comp, weights=A, minlength=n)
        small = (area[comp] < min_area) & ~np.isin(labels, keep)
        if not small.any():
            break
        # vote: neighbouring faces outside the island, weighted by shared count
        border = small[adj.row] & (comp[adj.row] != comp[adj.col])
        votes = sp.csr_matrix((np.ones(border.sum()), (comp[adj.row[border]], labels[adj.col[border]])),
                              shape=(n, labels.max() + 1)).toarray()
        winner = votes.argmax(1)
        has = votes.max(1) > 0
        fix = small & has[comp]
        labels = labels.copy()
        labels[fix] = winner[comp[fix]]
    return labels


def face_frames(V, T):
    C = V[T].mean(1)
    N = np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])
    N /= np.linalg.norm(N, axis=1)[:, None] + 1e-12
    return C, N


def smooth_geometry(V, T, sigma):
    """Vertex positions blurred along the surface by ~sigma mm (same heat step as the paint)."""
    return heat_solve(V, T, sigma, V)


def shoe_bands(V, T, labels, black, white, soles, rim=(1.5, 8.5), depth=18.0, edge=1.2):
    """Repaint each shoe from its geometry: black sole face, a white rim band of fixed width
    behind it, black upper. soles: list of (x0, x1) ranges holding one sole each.
    Also returns a value per vertex: mm inside the white rim (negative: black, nan: no shoe).
    The borders are cut along its zero line, so they don't step along the triangles."""
    # measure on a smoothed copy so surface ribbing doesn't steer the borders
    C, N = face_frames(smooth_geometry(V, T, 1.5), T)
    Vs = smooth_geometry(V, T, 3.0)      # smoother still, for the borders themselves
    white_mm = np.full(len(V), np.nan)
    A = face_areas(V, T)
    labels = labels.copy()
    touched = np.zeros(len(T), bool)
    for x0, x1 in soles:
        sole = (C[:, 0] > x0) & (C[:, 0] < x1) & (C[:, 1] < -83.5) & (C[:, 2] > 15.8) & (labels == black)
        n = np.average(N[sole], 0, weights=A[sole]); n /= np.linalg.norm(n)
        cen = np.average(C[sole], 0, weights=A[sole])
        s = (C - cen) @ n
        cen = cen + n * np.percentile(s[sole], 98)
        s = (C - cen) @ n
        rad = np.linalg.norm((C - cen) - np.outer(s, n), axis=1)
        near = (rad < np.percentile(rad[sole], 99) + 9) & (s > -depth) & (s < 2) & (C[:, 2] > 15.8)
        # sole outline in the sole plane, from the flat front of the sole (the paint there is noisy)
        e1 = np.cross(n, [0, 0, 1]); e1 /= np.linalg.norm(e1); e2 = np.cross(n, e1)
        face = near & (s > -rim[0]) & (N @ n > 0.6) & (rad < np.percentile(rad[sole], 99) + 2)
        uv = np.c_[(C - cen) @ e1, (C - cen) @ e2]
        from scipy.spatial import ConvexHull
        eq = ConvexHull(uv[face]).equations                       # unit normals, so this is mm
        out = (uv @ eq[:, :2].T + eq[:, 2]).max(1)               # mm outside the outline
        # the shoe: within 3 mm of the outline. Stray green specks on the rim count too; the
        # trouser leg (and the fist resting nearby) sit deeper than the rim
        shoe = near & (out < 3.0) & (np.isin(labels, [black, white]) | (s > -rim[1] - 1))
        idx = np.flatnonzero(shoe)
        # White between two smooth surfaces: a plane rim[1] behind the sole, and a 45-degree cone
        # around the sole outline. The cone crosses the rounded edge squarely; a limit on `out`
        # alone runs along the shoe's side wall and wanders. Treads are inside it, so black.
        vi = np.unique(T[idx])
        sv = (Vs[vi] - cen) @ n
        ov = (np.c_[(Vs[vi] - cen) @ e1, (Vs[vi] - cen) @ e2] @ eq[:, :2].T + eq[:, 2]).max(1)
        white_mm[vi] = np.minimum(sv + rim[1], (ov - sv - edge) / np.sqrt(2))
        labels[idx] = np.where(white_mm[T[idx]].mean(1) > 0, white, black)
        touched[idx] = True
    return labels, touched, white_mm


def clean_paint(V, T, labels, black, white, small=0.8, big=1.5, thin_mm=3.0, wide=1.5, log=print):
    """Returns new (V, T, labels): border triangles are split along smooth border curves."""
    F, fine, white_mm = clean_labels(V, T, labels, black, white, small, big, thin_mm, log)
    # border curves: a wide blur on the bands, a narrow one where thin features and shoes are
    fine_v = np.zeros(len(V), bool)
    fine_v[T[fine].ravel()] = True
    X = np.where(fine_v[:, None], label_fields(V, T, F, 4, 0.25), label_fields(V, T, F, 4, wide))
    # shoes: black against white comes from the distance to the rim, not from blurred triangles
    v = np.flatnonzero(~np.isnan(white_mm))
    bw, share = X[v, black] + X[v, white], np.clip(0.5 + white_mm[v] / 6, 0, 1)
    X[v, white], X[v, black] = bw * share, bw * (1 - share)
    V2, T2, L2 = split_along_borders(V, T, X)
    log(f"paint: {len(T2) - len(T)} triangles added along colour borders")
    return V2, T2, L2


def split_along_borders(V, T, X):
    """Cut every triangle whose corners prefer different colours along the iso-line between
    them, so borders are smooth curves instead of triangle staircases. Cuts are shared per
    edge, so the mesh stays watertight."""
    vl = X.argmax(1)
    L = vl[T]
    mixed = ~((L[:, 0] == L[:, 1]) & (L[:, 1] == L[:, 2]))
    extra, cut = [], {}

    def point(i, j):
        key = (i, j) if i < j else (j, i)
        if key not in cut:
            a, b = vl[i], vl[j]
            fi, fj = X[i, a] - X[i, b], X[j, a] - X[j, b]
            t = np.clip(fi / (fi - fj) if fi != fj else 0.5, 0.05, 0.95)
            extra.append(V[i] + t * (V[j] - V[i]))
            cut[key] = len(V) + len(extra) - 1
        return cut[key]

    def coord(k):
        return V[k] if k < len(V) else extra[k - len(V)]

    out_t, out_l = [], []
    for v in T[mixed]:
        l = vl[v]
        if l[0] != l[1] and l[1] != l[2] and l[0] != l[2]:
            s, p, q = v
            csp, cpq, cqs = point(s, p), point(p, q), point(q, s)
            extra.append((coord(csp) + coord(cpq) + coord(cqs)) / 3)
            m = len(V) + len(extra) - 1
            out_t += [(s, csp, m), (s, m, cqs), (p, cpq, m), (p, m, csp), (q, cqs, m), (q, m, cpq)]
            out_l += [l[0]] * 2 + [l[1]] * 2 + [l[2]] * 2
            continue
        k = 0 if l[1] == l[2] else (1 if l[0] == l[2] else 2)   # the odd corner first
        s, p, q = v[k], v[(k + 1) % 3], v[(k + 2) % 3]
        csp, csq = point(s, p), point(s, q)
        out_t += [(s, csp, csq), (csp, p, q), (csp, q, csq)]
        out_l += [vl[s], vl[p], vl[p]]
    V2 = np.concatenate([V, np.array(extra).reshape(-1, 3)])
    T2 = np.concatenate([T[~mixed], np.array(out_t, dtype=T.dtype).reshape(-1, 3)])
    L2 = np.concatenate([L[~mixed, 0], np.array(out_l, dtype=L.dtype)])
    return V2, T2, L2


def clean_labels(V, T, labels, black, white, small=0.8, big=2.5, thin_mm=3.0, log=print):
    """Per-triangle labels plus a mask of faces whose detail is fine (shoes, thin features).

    The base turns all black and the shoes are repainted from their geometry. Everything is then
    blurred twice: `big` straightens the wide bands and stripes; `small` keeps thin features
    (ear rings, screw heads) that the big blur would wipe out. Patches that the big blur loses
    are taken from the small one.
    """
    from scipy.spatial import cKDTree
    labels = labels.copy()
    labels[V[T][:, :, 2].max(1) < 15.7] = black          # base disc
    labels, shoes, white_mm = shoe_bands(V, T, labels, black, white, soles=[(10, 38), (62, 90)])
    A = face_areas(V, T)
    Ls = smooth_labels(V, T, labels, 4, sigma=small, min_island=4.0)
    Lb = smooth_labels(V, T, labels, 4, sigma=big, min_island=4.0)

    # Thin features: parts of the fine result under ~3 mm across
    # (ear rings, piping). The big blur wipes those out, so they come from the fine pass.
    C = V[T].mean(1)
    adj = face_adjacency(T).tocoo()
    same = Ls[adj.row] == Ls[adj.col]
    border = ~same
    width = cKDTree((C[adj.row[border]] + C[adj.col[border]]) / 2).query(C)[0]   # distance to a border
    # local half-width: spread the largest border distance ~3 mm through same-colour faces
    r, c = adj.row[same], adj.col[same]
    half_width = width.copy()
    for _ in range(int(3.0 / np.median(np.linalg.norm(C[r] - C[c], axis=1)))):
        np.maximum.at(half_width, r, half_width[c])
    thin = (half_width < thin_mm / 2) & ~shoes
    # only real features (> 15 mm²), not leftover streaks
    tt = thin[r] & thin[c]
    n, comp = connected_components(sp.csr_matrix((np.ones(tt.sum()), (r[tt], c[tt])), shape=(len(T),) * 2),
                                   directed=False)
    thin &= (np.bincount(comp, weights=A * thin, minlength=n) > 15.0)[comp]
    out = Lb.copy()
    if thin.any():
        near = np.unique(np.concatenate(cKDTree(C).query_ball_point(C[thin], 1.0)))
        out[near] = Ls[near]
        log(f"paint: {A[thin].sum():.0f} mm² of thin features kept from the fine pass")
    out[shoes] = labels[shoes]                          # shoes are already clean, from geometry
    fine = shoes.copy()
    if thin.any():
        fine[near] = True
    return absorb_islands(T, A, out, 4.0), fine, white_mm
