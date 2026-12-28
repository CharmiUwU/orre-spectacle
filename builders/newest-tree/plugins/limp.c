/* Solid bodies joined at points, falling limp on the floor y = 0 (extended position based dynamics, Mueller et al. 2020:
   small steps, one pass a step). Centimetres and seconds. Used through limp.py.
   A body follows the clip while drive is 1 and is free from the frame it turns 0; a free body keeps the speed it had. */
#include <math.h>
#include <stdlib.h>

typedef struct {
    double x, y, z;
} V;
typedef struct {
    double x, y, z, w;
} Q;
static inline V v3(double x, double y, double z) {
    V r = {x, y, z};
    return r;
}
static inline V add(V a, V b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
static inline V sub(V a, V b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline V mul(V a, double s) { return v3(a.x * s, a.y * s, a.z * s); }
static inline double dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline V cross(V a, V b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline double len(V a) { return sqrt(dot(a, a)); }
static inline Q qmul(Q a, Q b) {
    Q r = {a.w * b.x + a.x * b.w + a.y * b.z - a.z * b.y, a.w * b.y - a.x * b.z + a.y * b.w + a.z * b.x,
           a.w * b.z + a.x * b.y - a.y * b.x + a.z * b.w, a.w * b.w - a.x * b.x - a.y * b.y - a.z * b.z};
    return r;
}
static inline Q conj_(Q a) {
    Q r = {-a.x, -a.y, -a.z, a.w};
    return r;
}
static inline Q norm(Q a) {
    double n = 1 / sqrt(a.x * a.x + a.y * a.y + a.z * a.z + a.w * a.w);
    Q r = {a.x * n, a.y * n, a.z * n, a.w * n};
    return r;
}
static inline V rot(Q q, V v) {
    V u = {q.x, q.y, q.z}, t = mul(cross(u, v), 2);
    return add(add(v, mul(t, q.w)), cross(u, t));
}
static inline V unrot(Q q, V v) { return rot(conj_(q), v); }

typedef struct {
    V x, xp, v, w;
    Q q, qp;
    double im;
    V ii;
} B;

static inline V iinv(const B *b, V t) {
    V l = unrot(b->q, t);
    return rot(b->q, v3(l.x * b->ii.x, l.y * b->ii.y, l.z * b->ii.z));
}
static inline void turn(B *b, V r, double s) {
    Q d = {r.x * s, r.y * s, r.z * s, 0}, p = qmul(d, b->q);
    b->q.x += .5 * p.x;
    b->q.y += .5 * p.y;
    b->q.z += .5 * p.z;
    b->q.w += .5 * p.w;
    b->q = norm(b->q);
}
static inline double gen(const B *b, V r, V n) {
    V c = cross(r, n);
    return b->im + dot(c, iinv(b, c));
}
static inline void push(B *b, V r, V p, double s) {
    b->x = add(b->x, mul(p, s * b->im));
    turn(b, iinv(b, cross(r, p)), s);
}

/* bodies nb, frames nf at fps, ns steps a frame.
   par[nb] (-1: free) parents come first; rp[nf][nb][3] joint in the parent's frame, rc[nb][3] in its own; qt[nf][nb][4] wanted turn in the parent;
   k[nf][nb] torque a radian, lim[nb] radians; kd[nf] damping of the joints, damp[nf][nb] of speed (1/s);
   cb/cp[nc] contact points; im, ii inverse mass and inertia (own axes); drive[nf][nb], kx, kq: the clip's place of each body.
   dip[nc]: how far a contact point is under the floor when it is let go; the floor meets it there and comes up to 0 in DIP seconds.
   push0[nb][6] speed added when a body is let go (along, turning).  out x, q.  returns the number of steps with a failed number
   rn[nb], ro[nb], rq[][4], rm[nb] (or 0): turns in the parent that the look's own clips show (rn of them from ro on); no
   further than rm radians from the nearest */
int limp(int nb, int nf, int ns, double fps, double g, double mu, double bounce, const int *par, const double *im,
         const double *ii, const double *rp, const double *rc, const double *qt, const double *k, const double *lim,
         const double *kd, const double *damp, int nc, const int *cb, const double *cp, const double *dip,
         const double *drive, const double *kx, const double *kq, const double *push0, double *ox, double *oq,
         double *hit, const int *rn, const int *ro, const double *rq, const double *rm) {
    B *b = calloc(nb, sizeof(B));
    double *vn = calloc(nc, sizeof(double)), *ln = calloc(nc, sizeof(double));
    int bad = 0;
    const double h = 1 / fps / ns;
    double *fr = calloc(nb, sizeof(double)), *since = calloc(nb, sizeof(double));
    const double DIP = .5;
#define K3(a, f, i) v3((a)[((f) * nb + (i)) * 3], (a)[((f) * nb + (i)) * 3 + 1], (a)[((f) * nb + (i)) * 3 + 2])
#define K4(a, f, i)                                                                                                \
    ((Q){(a)[((f) * nb + (i)) * 4], (a)[((f) * nb + (i)) * 4 + 1], (a)[((f) * nb + (i)) * 4 + 2],                  \
         (a)[((f) * nb + (i)) * 4 + 3]})
    for (int i = 0; i < nb; i++) {
        b[i].x = K3(kx, 0, i);
        b[i].q = K4(kq, 0, i);
        b[i].im = 0;
        fr[i] = 0;
    }
    for (int f = 0; f < nf; f++) {
        for (int i = 0; i < nb; i++) {
            ox[(f * nb + i) * 3] = b[i].x.x;
            ox[(f * nb + i) * 3 + 1] = b[i].x.y;
            ox[(f * nb + i) * 3 + 2] = b[i].x.z;
            oq[(f * nb + i) * 4] = b[i].q.x;
            oq[(f * nb + i) * 4 + 1] = b[i].q.y;
            oq[(f * nb + i) * 4 + 2] = b[i].q.z;
            oq[(f * nb + i) * 4 + 3] = b[i].q.w;
        }
        if (f == nf - 1) break;
        double hard = 0;
        for (int i = 0; i < nb; i++) { /* let go */
            int free_ = drive[f * nb + i] < .5;
            if (free_ && !fr[i]) {
                b[i].im = im[i];
                b[i].ii = v3(ii[i * 3], ii[i * 3 + 1], ii[i * 3 + 2]);
                const double *p = push0 + i * 6;
                b[i].v = add(b[i].v, v3(p[0], p[1], p[2]));
                b[i].w = add(b[i].w, v3(p[3], p[4], p[5]));
                fr[i] = 1;
            }
            if (!free_) {
                b[i].im = 0;
                b[i].ii = v3(0, 0, 0);
                fr[i] = 0;
            }
        }
        for (int s = 0; s < ns; s++) {
            double t = (s + 1.) / ns;
            for (int i = 0; i < nb; i++) {
                b[i].xp = b[i].x;
                b[i].qp = b[i].q;
                if (!fr[i]) {
                    V a = K3(kx, f, i), c = K3(kx, f + 1, i);
                    Q p = K4(kq, f, i), q = K4(kq, f + 1, i);
                    double d = p.x * q.x + p.y * q.y + p.z * q.z + p.w * q.w;
                    if (d < 0) {
                        q.x = -q.x;
                        q.y = -q.y;
                        q.z = -q.z;
                        q.w = -q.w;
                    }
                    b[i].x = add(mul(a, 1 - t), mul(c, t));
                    Q m = {p.x + (q.x - p.x) * t, p.y + (q.y - p.y) * t, p.z + (q.z - p.z) * t,
                           p.w + (q.w - p.w) * t};
                    b[i].q = norm(m);
                    continue;
                }
                double dm = 1 / (1 + damp[f * nb + i] * h);
                b[i].v.y -= g * h;
                b[i].v = mul(b[i].v, dm);
                b[i].w = mul(b[i].w, dm);
                double wl = len(b[i].w), wm = .35 / h;
                if (wl > wm) b[i].w = mul(b[i].w, wm / wl);
                b[i].x = add(b[i].x, mul(b[i].v, h));
                turn(&b[i], b[i].w, h);
            }
            for (int pass = 0; pass < 2; pass++)
                for (int n = 0; n < nb; n++) {
                    int i = pass ? nb - 1 - n : n, p = par[i];
                    if (p < 0) continue;
                    B *c = b + i, *a = b + p;
                    if (c->im == 0 && a->im == 0) continue;
                    if (!pass) { /* the turn it wants, softly; its limit, hard */
                        Q w0 = K4(qt, f, i), w1 = K4(qt, f + 1, i);
                        if (w0.x * w1.x + w0.y * w1.y + w0.z * w1.z + w0.w * w1.w < 0) {
                            w1.x = -w1.x;
                            w1.y = -w1.y;
                            w1.z = -w1.z;
                            w1.w = -w1.w;
                        }
                        Q w = {w0.x + (w1.x - w0.x) * t, w0.y + (w1.y - w0.y) * t, w0.z + (w1.z - w0.z) * t,
                               w0.w + (w1.w - w0.w) * t};
                        w = norm(w);
                        Q e = qmul(c->q, conj_(qmul(a->q, w)));
                        if (e.w < 0) {
                            e.x = -e.x;
                            e.y = -e.y;
                            e.z = -e.z;
                            e.w = -e.w;
                        }
                        double sn = sqrt(e.x * e.x + e.y * e.y + e.z * e.z);
                        if (sn > 1e-9) {
                            V ax = v3(e.x / sn, e.y / sn, e.z / sn);
                            double th = 2 * atan2(sn, e.w), wa = dot(ax, iinv(a, ax)), wc = dot(ax, iinv(c, ax)),
                                   kk = k[f * nb + i] * (1 - t) + k[(f + 1) * nb + i] * t;
                            double over = th - lim[i], d = kk > 0 ? -th / (wa + wc + 1 / (kk * h * h)) : 0;
                            if (over > 0) {
                                double hd = -over / (wa + wc) * .5;
                                if (hd < d) d = hd;
                            }
                            if (wa + wc > 0) {
                                turn(c, iinv(c, ax), d);
                                turn(a, iinv(a, ax), -d);
                            }
                        }
                        if (rn && rn[i]) { /* no further than its own clips take it */
                            Q r = qmul(conj_(a->q), c->q), m = w;
                            double bd = fabs(r.x * w.x + r.y * w.y + r.z * w.z + r.w * w.w);
                            for (int j = ro[i]; j < ro[i] + rn[i]; j++) {
                                const double *o = rq + j * 4;
                                double dd = fabs(r.x * o[0] + r.y * o[1] + r.z * o[2] + r.w * o[3]);
                                if (dd > bd) {
                                    bd = dd;
                                    m = (Q){o[0], o[1], o[2], o[3]};
                                }
                            }
                            e = qmul(c->q, conj_(qmul(a->q, m)));
                            if (e.w < 0) {
                                e.x = -e.x;
                                e.y = -e.y;
                                e.z = -e.z;
                                e.w = -e.w;
                            }
                            sn = sqrt(e.x * e.x + e.y * e.y + e.z * e.z);
                            if (sn > 1e-9) {
                                V ax = v3(e.x / sn, e.y / sn, e.z / sn);
                                double over = 2 * atan2(sn, e.w) - rm[i], wa = dot(ax, iinv(a, ax)),
                                       wc = dot(ax, iinv(c, ax));
                                if (over > 0 && wa + wc > 0) {
                                    double hd = -over / (wa + wc) * .8;
                                    turn(c, iinv(c, ax), hd);
                                    turn(a, iinv(a, ax), -hd);
                                }
                            }
                        }
                    }
                    V r0 = K3(rp, f, i), r1 = K3(rp, f + 1, i), ra = rot(a->q, add(mul(r0, 1 - t), mul(r1, t))),
                      rb = rot(c->q, v3(rc[i * 3], rc[i * 3 + 1], rc[i * 3 + 2])),
                      d = sub(add(c->x, rb), add(a->x, ra));
                    double l = len(d);
                    if (l > 1e-9) {
                        V nn = mul(d, 1 / l);
                        double wt = gen(a, ra, nn) + gen(c, rb, nn);
                        if (wt > 0) {
                            V p_ = mul(nn, l / wt);
                            push(c, rb, p_, -1);
                            push(a, ra, p_, 1);
                        }
                    }
                }
            for (int j = 0; j < nc; j++) { /* the floor, with grip */
                B *a = b + cb[j];
                ln[j] = 0;
                if (a->im == 0) continue;
                V r = rot(a->q, v3(cp[j * 3], cp[j * 3 + 1], cp[j * 3 + 2]));
                double lift = 1 - since[cb[j]] / DIP, y = a->x.y + r.y + (lift > 0 ? dip[j] * lift : 0);
                if (y >= 0) continue;
                V up = v3(0, 1, 0);
                double w = gen(a, r, up), l = -y / w;
                V rq = rot(a->qp, v3(cp[j * 3], cp[j * 3 + 1], cp[j * 3 + 2]));
                vn[j] = a->v.y + cross(a->w, r).y;
                push(a, r, up, l);
                ln[j] = l;
                r = rot(a->q, v3(cp[j * 3], cp[j * 3 + 1], cp[j * 3 + 2]));
                V dp = sub(add(a->x, r), add(a->xp, rq));
                dp.y = 0;
                double s_ = len(dp);
                if (s_ > 1e-9) {
                    V tn = mul(dp, 1 / s_);
                    double wt = gen(a, r, tn), lt = s_ / wt;
                    if (lt > mu * l) lt = mu * l;
                    push(a, r, tn, -lt);
                }
            }
            for (int i = 0; i < nb; i++) {
                if (fr[i]) since[i] += h;
                b[i].v = mul(sub(b[i].x, b[i].xp), 1 / h);
                Q d = qmul(b[i].q, conj_(b[i].qp));
                double sg = d.w < 0 ? -2 / h : 2 / h;
                b[i].w = v3(d.x * sg, d.y * sg, d.z * sg);
                if (!(b[i].x.y == b[i].x.y)) {
                    bad++;
                }
            }
            for (int j = 0; j < nc; j++)
                if (ln[j] > 0) { /* the rebound */
                    B *a = b + cb[j];
                    V r = rot(a->q, v3(cp[j * 3], cp[j * 3 + 1], cp[j * 3 + 2]));
                    double now = a->v.y + cross(a->w, r).y;
                    V up = v3(0, 1, 0);
                    double e = vn[j] < -g * h * 6 ? bounce : 0, want = -e * vn[j];
                    if (want < 0) want = 0;
                    if (-vn[j] > hard) hard = -vn[j];
                    double dv = want - now;
                    if (now > want && now < 0) dv = 0;
                    if (now > want) dv = want - now;
                    V p = mul(up, dv / gen(a, r, up));
                    a->v = add(a->v, mul(p, a->im));
                    a->w = add(a->w, iinv(a, cross(r, p)));
                }
            for (int i = 0; i < nb; i++) {
                int p = par[i];
                if (p < 0 || (b[i].im == 0 && b[p].im == 0)) continue; /* loose joints calm down */
                V dw = sub(b[p].w, b[i].w);
                double l = len(dw);
                if (l < 1e-9) continue;
                V n = mul(dw, 1 / l);
                double w = dot(n, iinv(b + i, n)) + dot(n, iinv(b + p, n));
                if (w <= 0) continue;
                double c = kd[f] * h;
                if (c > 1) c = 1;
                V im_ = mul(n, l * c / w);
                b[i].w = add(b[i].w, iinv(b + i, im_));
                b[p].w = sub(b[p].w, iinv(b + p, im_));
            }
        }
        hit[f] = hard;
    }
    free(b);
    free(vn);
    free(ln);
    free(fr);
    free(since);
    return bad;
}
