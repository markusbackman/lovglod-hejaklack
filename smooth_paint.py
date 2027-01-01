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
    redraw_sleeves_and_ears(V, T, X, green=0, yellow=1, white=white, log=log)
    straighten_borders(V, T, X, log=log)
    V2, T2, L2 = split_along_borders(V, T, X)
    L2 = absorb_islands(T2, face_areas(V2, T2), L2, 4.0)
    log(f"paint: {len(T2) - len(T)} triangles added along colour borders")
    return V2, T2, L2


# --- borders drawn from fitted curves ------------------------------------------
# All positions are mm at 1.7x (the scale clean_paint runs at). X holds a score per vertex and
# colour; the borders are cut where the two best scores are equal.

# Sleeve stripes: a point on the yellow/white border plane's axis, the axis (towards yellow), the
# mean radius.
# all_round: paint the whole circle; otherwise only the angles where the stripes show now.
SLEEVES = [dict(c=(88.75, -54.31, 63.81), n=(0.66, -0.169, 0.732), r=8.7, all_round=True),
           dict(c=(17.82, -56.96, 42.83), n=(0.426, 0.533, 0.731), r=9.35, all_round=False)]
# Ear pads: side (+x / -x), centre of the yellow ring (y, z) and its mean radius. The free one
# first: the other ring is partly behind the waving arm and borrows its shape.
EARS = [dict(side=-1, c=(-45.23, 82.64), r=12.35), dict(side=1, c=(-45.23, 82.64), r=12.35)]
EAR_RING = 1.2          # width of the ring: the raised bead
# Yellow left-overs under the ear pads (centre, radius): painted green
EAR_SPOTS = [((17.0, -54.1, 70.1), 7.0), ((83.0, -52.0, 69.5), 8.0)]


def border_points(V, T, X, a, b):
    """Points on the border between colours a and b."""
    V2, T2, L2 = split_along_borders(V, T, X)
    at = np.zeros((len(V2), X.shape[1]), bool)
    at[T2.ravel(), np.repeat(L2, 3)] = True
    return V2[at[:, a] & at[:, b]]


def vertex_normals(V, T):
    N, fn = np.zeros_like(V), np.cross(V[T[:, 1]] - V[T[:, 0]], V[T[:, 2]] - V[T[:, 0]])
    for i in range(3):
        np.add.at(N, T[:, i], fn)
    return N / (np.linalg.norm(N, axis=1)[:, None] + 1e-12)


def fourier(angle, order):
    k = np.arange(1, order + 1)
    return np.c_[np.ones(len(angle)), np.cos(np.outer(angle, k)), np.sin(np.outer(angle, k))]


def robust_fit(A, y, keep=0.3, rounds=8):
    """Least squares that drops points further than `keep` from the curve."""
    ok = np.abs(y - np.median(y)) < 4 * keep
    for _ in range(rounds):
        c = np.linalg.lstsq(A[ok], y[ok], rcond=None)[0]
        ok = np.abs(A @ c - y) < keep
    return c


def redraw_sleeves_and_ears(V, T, X, green, yellow, white, log=print):
    """Meshy's paint leaks here: yellow runs past the raised stripe on the waving arm, the ear
    rings change width, and a yellow patch sits under each ear pad. These borders are redrawn
    from smooth curves fitted to the parts that are right."""
    arms = np.zeros(len(V), bool)
    N = vertex_normals(V, T)
    yw, gy, gw = (border_points(V, T, X, a, b) for a, b in ((yellow, white), (green, yellow), (green, white)))
    for i, s in enumerate(SLEEVES):
        c, n = np.array(s["c"]), np.array(s["n"]) / np.linalg.norm(s["n"])
        e1 = np.cross(n, [0, 0, 1]); e1 /= np.linalg.norm(e1); e2 = np.cross(n, e1)

        def polar(P):
            q = P - c
            u, w = q @ e1, q @ e2
            return q @ n, np.arctan2(w, u), np.hypot(u, w)

        def near(P, lo, hi):
            t, a, rad = polar(P)
            k = (rad < s["r"] + 1.3) & (rad > s["r"] - 2) & (t > lo) & (t < hi)
            return t[k], a[k], rad[k]

        t0, a0, r0 = near(yw, -0.6, 0.6)
        mid = robust_fit(fourier(a0, 2), t0)
        t1, a1, r1 = near(gw, -4.5, -2.3)
        low = robust_fit(fourier(a1, 1), t1)
        t2, a2, r2 = near(gy, 2.0, 4.6)
        ok = np.abs(t2 + fourier(a2, 1) @ low) < 0.7          # the stripes are equally wide
        top = robust_fit(fourier(a2[ok], 1), t2[ok])
        rad_fit = robust_fit(fourier(np.r_[a0, a1, a2], 2), np.r_[r0, r1, r2], keep=0.9)

        t, a, rad = polar(V)
        d = rad - fourier(a, 2) @ rad_fit
        # the arm's own surface faces away from its axis; what it leans against faces the arm
        outward = (N @ e1) * np.cos(a) + (N @ e2) * np.sin(a) > 0.15
        v = np.flatnonzero((np.abs(t) < 8.5) & (d < 0.6) & (d > -3.0) & outward)
        seen = np.histogram(a0, bins=72, range=(-np.pi, np.pi))[0] > 0
        v = v[s["all_round"] | seen[np.clip(((a[v] + np.pi) / (2 * np.pi) * 72).astype(int), 0, 71)]]
        m, l, h = fourier(a[v], 2) @ mid, fourier(a[v], 1) @ low, fourier(a[v], 1) @ top
        X[v] = -10.0
        X[v, yellow] = np.minimum(t[v] - m, h - t[v]) / 6
        X[v, white] = np.minimum(t[v] - l, m - t[v]) / 6
        X[v, green] = np.maximum(l - t[v], t[v] - h) / 6
        X[v] += 0.5
        arms[v] = True
        arms |= (np.abs(t) < 14) & (d < 0.6) & outward
        log(f"paint: sleeve {i}: {len(v)} vertices, yellow {(h - m).mean():.2f} mm, white {(m - l).mean():.2f} mm wide")

    for c, r in EAR_SPOTS:
        v = (np.linalg.norm(V - c, axis=1) < r) & (V[:, 2] > 64.5) & (X.argmax(1) == yellow) & ~arms
        X[v, green], X[v, yellow] = X[v, yellow], X[v, green]

    shape = None
    for e in EARS:
        side = (V[:, 0] - 49.4) * e["side"]
        a, R = np.arctan2(V[:, 2] - e["c"][1], V[:, 1] - e["c"][0]), np.hypot(V[:, 1] - e["c"][0], V[:, 2] - e["c"][1])
        y = np.flatnonzero((X.argmax(1) == yellow) & (np.abs(R - e["r"]) < 2.2) & (side > 37.5) & (side < 42.5))
        bins = ((a[y] + np.pi) / (2 * np.pi) * 90).astype(int) % 90
        ang, mid, x = [], [], []
        for b in np.unique(bins):
            q = R[y[bins == b]]
            if len(q) >= 5:
                ang.append((b + 0.5) / 90 * 2 * np.pi - np.pi)
                mid.append((np.percentile(q, 3) + np.percentile(q, 97)) / 2)
                x.append(np.median(side[y[bins == b]]))
        ang = np.array(ang)
        if shape is None:
            shape = robust_fit(fourier(ang, 4), np.array(mid), keep=0.35)
            c_mid = shape
        else:                                              # same shape, moved and scaled to fit
            c_mid = shape.copy()
            k = robust_fit(fourier(ang, 1), np.array(mid) - fourier(ang, 4) @ shape, keep=0.3)
            c_mid[[0, 1, 5]] += k
        c_x = robust_fit(fourier(ang, 3), np.array(x), keep=0.5)
        off = R - fourier(a, 4) @ c_mid
        seen = np.zeros(90, bool); seen[np.unique(bins)] = True
        seen |= np.roll(seen, 1) | np.roll(seen, -1)
        v = np.flatnonzero((np.abs(off) < 4) & (np.abs(side - fourier(a, 3) @ c_x) < 1.5) & ~arms
                           & seen[((a + np.pi) / (2 * np.pi) * 90).astype(int) % 90] & (X.argmax(1) != white))
        f = (EAR_RING / 2 - np.abs(off[v])) / 6
        X[v] = -10.0
        X[v, yellow], X[v, green] = 0.5 + f, 0.5 - f
        log(f"paint: ear ring: {len(v)} vertices, {seen.sum() * 4} degrees")


def straighten_borders(V, T, X, reach=2.0, window=6.0, log=print):
    """Irons the last waves out of the yellow/green borders (scarf, helmet stripe, waist). Each
    vertex near one is measured against a parabola fitted to the border within `window` mm.
    Corners and ends, where a parabola doesn't fit, are left alone."""
    from scipy.spatial import cKDTree
    Vs = smooth_geometry(V, T, 2.0)
    N = vertex_normals(Vs, T)
    B = border_points(V, T, X, 0, 1)
    tree, vt = cKDTree(B), cKDTree(V)
    done = np.zeros(len(V), bool)
    for s in SLEEVES:
        done |= np.linalg.norm(V - s["c"], axis=1) < 12
    for e in EARS:
        done |= ((V[:, 0] - 49.4) * e["side"] > 36) & (np.abs(np.hypot(V[:, 1] - e["c"][0], V[:, 2] - e["c"][1]) - e["r"]) < 4)
    dist = tree.query(V)[0]
    todo = np.flatnonzero((dist < reach) & ~done & (X[:, 0] + X[:, 1] > 0.8))
    score = X[:, 1] - X[:, 0]
    new = {}
    for v, nb in zip(todo, tree.query_ball_point(V[todo], window)):
        P = B[nb] - V[v]
        n = N[v]
        P = P - np.outer(P @ n, n)
        w = np.exp(-0.5 * (np.linalg.norm(B[nb] - V[v], axis=1) / (window / 2)) ** 2)
        c = np.average(P, 0, weights=w)
        q = (P - c) * w[:, None] ** 0.5
        u = np.linalg.svd(q, full_matrices=False)[2][0] if len(nb) >= 12 else None
        if u is None:
            continue
        x = np.cross(n, u)
        a, h = P @ u, P @ x
        if a.min() > -3.5 or a.max() < 3.5:
            continue                                   # an end
        A = np.c_[np.ones(len(a)), a, a * a]
        W = w[:, None] ** 0.5
        k = np.linalg.lstsq(A * W, h * W[:, 0], rcond=None)[0]
        if np.sqrt(np.average((A @ k - h) ** 2, weights=w)) > 0.3:
            continue                                   # a corner, or two borders
        g = vt.query_ball_point(V[v], 2.5)
        D = V[g] - V[v]
        ga, gh = D @ u, D @ x
        sgn = np.sign(np.sum((gh - (k[0] + k[1] * ga + k[2] * ga * ga)) * score[g]))
        f = -k[0] * sgn
        if f * score[v] < 0 and tree.query(V[v])[0] > 0.5:
            continue                                   # waves are small; this is another border
        new[v] = f
    # fade between straightened and untouched stretches, so the border doesn't jump there
    got = np.array([v in new for v in todo])
    near = cKDTree(V[todo])
    for v, nb in zip(todo[got], near.query_ball_point(V[todo[got]], 2.0)):
        w = np.clip(2 * got[nb].mean() - 1, 0, 1)
        total, old = X[v, 0] + X[v, 1], X[v, 1] - X[v, 0]
        diff = w * np.clip(new[v] / 3, -1, 1) * total + (1 - w) * old
        X[v, 1], X[v, 0] = (total + diff) / 2, (total - diff) / 2
    log(f"paint: {len(new)} of {len(todo)} vertices along yellow/green borders straightened")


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
