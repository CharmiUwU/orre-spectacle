"""One body laid over another of the same shape: Sword's model of a Pokemon over the model a newer game has of it, both in
their bind pose. The fit is a size, a turn and a shift, found from nearest points: `lay` for the whole body, `patch` once more
for what lies round one point."""
import numpy as np


def nearest(A, B, below=None):
    """for every point of A the nearest of B: (index, distance). below: only points of B not lower than this much
    under the point of A"""
    idx, d, b2 = np.empty(len(A), int), np.empty(len(A)), (B ** 2).sum(1)
    for i in range(0, len(A), 512):
        a = A[i:i + 512]
        m = (a ** 2).sum(1)[:, None] + b2 - 2 * a @ B.T
        if below is not None: m = m + 1e12 * (B[:, 1][None] < a[:, 1][:, None] - below)
        k = m.argmin(1)
        idx[i:i + 512] = k
        d[i:i + 512] = np.sqrt(np.maximum(m[np.arange(len(a)), k], 0))
    return idx, d


def similarity(A, B, turn=True):
    """(size, turn, shift) with which size * turn @ a + shift comes nearest to b (least squares)"""
    ca, cb = A.mean(0), B.mean(0)
    a, b = A - ca, B - cb
    if turn:
        U, S, Vt = np.linalg.svd(b.T @ a)
        E = np.diag([1, 1, np.sign(np.linalg.det(U @ Vt))])
        R = U @ E @ Vt
        s = (S * np.diag(E)).sum() / (a ** 2).sum()
    else:
        R = np.eye(3)
        s = (a * b).sum() / (a ** 2).sum()
    return s, R, cb - s * R @ ca


def some(P, n, seed=0):
    """n of the points, the same ones every time"""
    if len(P) <= n: return P
    return P[np.random.default_rng(seed).choice(len(P), n, replace=False)]


def lay(Q, P):
    """(the fit that brings the body Q onto the body P, what is left between them as shares of the size: the middle and the
    90% distance from Q to P, and the same from P to Q)"""
    a, b, c, d = Q.min(0), Q.max(0), P.min(0), P.max(0)  # (to begin with: their boxes)
    s = float((d - c)[1] / (b - a)[1])
    R, t = np.eye(3), (c + d) / 2 - s * (a + b) / 2
    Q, P = some(Q, 900), some(P, 3500)
    H = np.ptp(P, 0).max()
    for k in range(14):
        i, d = nearest(s * Q @ R.T + t, P)
        g = d <= np.quantile(d, .8)
        fit = similarity(Q[g], P[i[g]], k > 3)
        if not .3 < fit[0] / s < 3: break
        s, R, t = fit
    A = s * Q @ R.T + t
    d, e = nearest(A, P)[1], nearest(some(P, 900, 1), A)[1]
    return (s, R, t), [float(np.median(d) / H), float(np.quantile(d, .9) / H), float(np.median(e) / H), float(np.quantile(e, .9) / H)]


def patch(q, Q, P, fit):
    """(where the point q of the body Q lies on the body P, how far the two stay apart round it, as a share of the size)"""
    s, R, t = fit
    H, first = np.ptp(P, 0).max(), s * R @ q + t
    d = np.sqrt(((Q - q) ** 2).sum(1))
    size, r = np.ptp(Q, 0).max(), .16
    while (d < r * size).sum() < 60 and r < .6: r *= 1.3
    A, B = Q[d < r * size], P[((P - first) ** 2).sum(1) < (2.2 * r * H) ** 2]
    if len(A) < 20 or len(B) < 20: return first, 1.0
    A, B = some(A, 500), some(B, 2500)
    for k in range(10):
        i, e = nearest(s * A @ R.T + t, B)
        g = e <= np.quantile(e, .75)
        new = similarity(A[g], B[i[g]], k > 2)
        if not .85 < new[0] / fit[0] < 1.18: break
        s, R, t = new
    return s * R @ q + t, float(np.median(nearest(s * A @ R.T + t, B)[1]) / H)
