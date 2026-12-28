/* raster.c: the inner loop of the portrait builder, a small triangle rasteriser with smooth textures, light per pixel from
 * any side, a rim light, a clear background and a map of which part each pixel shows. */
#include <math.h>
#include <stdint.h>

typedef uint8_t u8;

/* a texel's place under the wrap modes clamp (0), repeat (1) and mirror (2) */
static inline int wrapped(int i, int n, int mode)
{
    if (mode == 0) return i < 0 ? 0 : i >= n ? n - 1 : i;
    if (mode == 2) {
        i %= 2 * n;
        if (i < 0) i += 2 * n;
        return i < n ? i : 2 * n - 1 - i;
    }
    i %= n;
    return i < 0 ? i + n : i;
}

static inline void sample(const u8 *t, int w, int h, int ws, int wt, float u, float v, float *o)
{
    if (!(u > -1e5f && u < 1e5f)) u = 0;
    if (!(v > -1e5f && v < 1e5f)) v = 0;
    float x = u * w - .5f, y = v * h - .5f;
    int ix = (int)floorf(x), iy = (int)floorf(y);
    float fx = x - ix, fy = y - iy;
    int x0 = wrapped(ix, w, ws), x1 = wrapped(ix + 1, w, ws), y0 = wrapped(iy, h, wt), y1 = wrapped(iy + 1, h, wt);
    const u8 *a = t + (y0 * w + x0) * 4, *b = t + (y0 * w + x1) * 4, *c = t + (y1 * w + x0) * 4, *d = t + (y1 * w + x1) * 4;
    for (int k = 0; k < 4; k++)
        o[k] = ((a[k] * (1 - fx) + b[k] * fx) * (1 - fy) + (c[k] * (1 - fx) + d[k] * fx) * fy) / 255.f;
}

/* xyz: screen x, y and depth (nearer is smaller); nrm: x right, y up, z to the viewer.
 * mode: 0 solid, 1 cut out, 2 blended with depth, 3 blended without, 4 / 5 light added with / without depth.
 * light: x y z, ambient, diffuse, sky (more ambient from above), rim strength, rim power, the most there is. */
void draw(int W, int H, float *img, float *zb, int *ids, int id, int nt, const int *tri, const float *xyz, const float *uv,
          const float *nrm, const u8 *vis, const u8 *tex, int tw, int th, int ws, int wt, const float *col, float alpha,
          int mode, int cull, int texalpha, int lit, const float *P)
{
    for (int t = 0; t < nt; t++) {
        const int *v = tri + t * 3;
        if (!vis[v[0]] || !vis[v[1]] || !vis[v[2]]) continue;
        const float *a = xyz + v[0] * 3, *b = xyz + v[1] * 3, *c = xyz + v[2] * 3;
        float ar = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
        if (fabsf(ar) < 1e-9f || ar != ar) continue;
        if (cull && ar < 0) continue;
        int x0 = (int)floorf(fminf(a[0], fminf(b[0], c[0]))), x1 = (int)ceilf(fmaxf(a[0], fmaxf(b[0], c[0])));
        int y0 = (int)floorf(fminf(a[1], fminf(b[1], c[1]))), y1 = (int)ceilf(fmaxf(a[1], fmaxf(b[1], c[1])));
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > W - 1) x1 = W - 1;
        if (y1 > H - 1) y1 = H - 1;
        const float *na = nrm + v[0] * 3, *nb = nrm + v[1] * 3, *nc = nrm + v[2] * 3;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                float px = x + .5f, py = y + .5f;
                float w0 = ((b[0] - px) * (c[1] - py) - (c[0] - px) * (b[1] - py)) / ar;
                float w1 = ((c[0] - px) * (a[1] - py) - (a[0] - px) * (c[1] - py)) / ar, w2 = 1 - w0 - w1;
                if (w0 < 0 || w1 < 0 || w2 < 0) continue;
                float z = a[2] * w0 + b[2] * w1 + c[2] * w2;
                long k = (long)y * W + x;
                if (z >= zb[k]) continue;
                float r = col[0], g = col[1], bl = col[2], al = alpha;
                if (tex) {
                    float q[4];
                    const float *A = uv + v[0] * 2, *B = uv + v[1] * 2, *C = uv + v[2] * 2;
                    sample(tex, tw, th, ws, wt, A[0] * w0 + B[0] * w1 + C[0] * w2, A[1] * w0 + B[1] * w1 + C[1] * w2, q);
                    r *= q[0];
                    g *= q[1];
                    bl *= q[2];
                    if (texalpha) al *= q[3];
                }
                if (mode == 1 && al < .5f) continue;
                if (al <= .004f) continue;
                if (mode < 2) al = 1;
                float *o = img + k * 4;
                if (mode >= 4) {
                    o[0] += r * al;
                    o[1] += g * al;
                    o[2] += bl * al;
                    float m = fmaxf(r, fmaxf(g, bl)) * al;
                    if (m > o[3]) o[3] = m > 1 ? 1 : m;
                    if (mode == 4) zb[k] = z;
                    continue;
                }
                if (lit) {
                    float nx = na[0] * w0 + nb[0] * w1 + nc[0] * w2, ny = na[1] * w0 + nb[1] * w1 + nc[1] * w2;
                    float nz = na[2] * w0 + nb[2] * w1 + nc[2] * w2, l = sqrtf(nx * nx + ny * ny + nz * nz);
                    if (l < 1e-6f) {
                        nx = 0;
                        ny = 0;
                        nz = 1;
                    } else {
                        nx /= l;
                        ny /= l;
                        nz /= l;
                    }
                    if (ar < 0) {
                        nx = -nx;
                        ny = -ny;
                        nz = -nz;
                    }
                    float d = nx * P[0] + ny * P[1] + nz * P[2];
                    if (d < 0) d = 0;
                    float s = P[3] + P[4] * d + P[5] * ny;
                    if (s > P[8]) s = P[8];
                    if (s < 0) s = 0;
                    float f = 1 - (nz < 0 ? 0 : nz), rm = P[6] * powf(f, P[7]) * (.35f + .65f * (ny * .5f + .5f));
                    r = r * s + rm;
                    g = g * s + rm;
                    bl = bl * s + rm;
                }
                if (r > 1) r = 1;
                if (g > 1) g = 1;
                if (bl > 1) bl = 1;
                o[0] = r * al + o[0] * (1 - al);
                o[1] = g * al + o[1] * (1 - al);
                o[2] = bl * al + o[2] * (1 - al);
                o[3] = al + o[3] * (1 - al);
                if (ids && al >= .5f) ids[k] = id;
                if (mode != 3) zb[k] = z;
            }
    }
}
