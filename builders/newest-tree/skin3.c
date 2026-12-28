/* skin3: one material's finished skin, baked in UV space; and a picture as the console's compressed format.
 *
 * skin3 IN OUT
 * IN (little endian), what every bake has:
 *   u32 magic 'SKB1', u32 out_w, out_h, work_w, work_h, flags
 *     flags: 1 shade by the normal map and the mesh normals, 2 AO, 4 emission, 8 flip the normal map's green,
 *            16 layers: mask channel k paints layer k (else the albedo alone), 32 the shade alone, at half its strength,
 *            64 toon (Z-A's IkCharacter): lit texels take the layers' colours, shaded ones their shadowing colours,
 *            128 the normal map's own UV transform (4 floats after the shadows),
 *            256 metal reflection (flag 64 only): f32 metal[4] (each layer's MetallicLayerN, 0 none) after the normal
 *                map's UV transform; a metal layer's texels are shaded by what they reflect (see env_of),
 *            512 eyes: where the layers cover at least half a texel, the albedo's leftover share is taken out
 *   f32 key[3] (model space, normalised here), key_strength, fill_strength, ambient, detail, form, ao_strength
 *   f32 uv[4]: scale u, scale v, offset u, offset v (the material's UVScaleOffset); u32 wrap s, t (0 repeat, 1 clamp,
 *       2 mirror: where a texel of the mesh lands in the texture)
 *   f32 layer[4][4]: rgb linear, a: 1 used / 0 not
 *   f32 emis[5][4]: rgb linear, intensity; [0] the material's own (EmissionColor x EmissionIntensity, with the emission
 *       map or the albedo), [1..4] per layer (the layer's mask)
 *   f32 shadow[5][4] (flag 64 only): rgb linear, a used; [0] the material's ShadowingColor, [1..4] each layer's
 *   (here the blocks of flags 1024, 4096 and 8192, below)
 *   5 textures: albedo, mask, normal, ao, emission map: each u32 w, h, then w*h*4 bytes (w = 0: none)
 *   (flag 1024: the second mask, the clear-coat normal, the inner picture)
 *   u32 ntri, then ntri * 3 vertices of f32 u, v, nx, ny, nz, tx, ty, tz, tw (flag 1024: and their second UV)
 *
 * Flag 1024, what the materials of the newer games also use, after the metal weights:
 *   f32 scale[5]: each layer's LayerMaskScale; f32 uvt[7][4], u32 wrap[7][2]: each texture's own placement, from the baked
 *   texture's space; f32 layer5[4], emis5[4], shadow5[4], metal5: the fifth layer, painted by the second mask's red
 *   u32 mode: 1 glow replaces colour (EnableLerpBaseColorEmission), 4 keep alpha, 8 a clear-coat highlight, 16 a colour over
 *       white keeps its hue, 32 the layers cover the picture (it is not multiplied into them), 64 a glow over white is cut
 *       channel by channel, 128 the fifth layer covers the picture
 *   f32 base[4]: the material's BaseColor; f32 the highlight's half angle's cosine; f32 spotc[4]: its colour, strength
 *   u32 n, then n of (u32 last triangle + 1, f32 direction[3], model space, f32 the half angle's cosine): each eye's own light
 *   u32 space (the UV set the baked space lies in: 0, 1); u32 src[8]: where each texture is read: 0 from the baked space,
 *       1 from the mesh's first UV set, 2 its second (through the texture's own placement, the mean of all triangles that
 *       share the texel); f32 uvt[4], u32 wrap[2] of the inner picture of ice and gems (BaseColorMap1); f32 inner[4]: that
 *       picture's colour and weight
 *   Flag 4096: f32 lift: every texel brighter by this, up to white, its hue kept (see knee); f32 own[6]: how much of its
 *       colour the picture under the layers and each layer shows by the light that falls on it (a metal iris: a third; the
 *       rest of an eye's colour is its glow). Eyes (flag 512): the glow is lifted with the colour
 *   Flag 8192: f32 behind[3], u32 how: a see-through material made for a console that mixes the numbers on the screen, where
 *       the games mix light (see the end): behind: the light usually behind it; how: 0 laid over by its alpha, 1 added,
 *       3 drawn solid, as it looks over the thing it always lies before
 * OUT: u32 w, h, then w*h*4 bytes RGBA, sRGB, rows top down; on stdout the coverage (texels any triangle covers, as a
 * fraction), the mean shade, and how much of what the covered texels show is their own glow.
 *
 * skin3 cmpr IN OUT: see fit_block.
 *
 * Build: cc -O2 -o skin3 skin3.c -lm */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t w, h; uint8_t* px; float t[4]; uint32_t ws, wt; int moved; int src; } Tex;
static float lin[256];

static float to_srgb(float x)
{
    if (x <= 0) return 0;
    if (x >= 1) return 255;
    return 255.0f * (x <= 0.0031308f ? x * 12.92f : 1.055f * powf(x, 1 / 2.4f) - 0.055f);
}

/* bilinear, wrapping; c: channel; as 0..1 (raw, not linearised) */
static int wrapi(int x, int n, uint32_t mode);
static float sample(const Tex* t, float u, float v, int c)
{
    if (t->moved) {
        u = u * t->t[0] + t->t[2]; v = v * t->t[1] + t->t[3];
        float x = u * t->w - 0.5f, y = v * t->h - 0.5f;
        int x0 = (int)floorf(x), y0 = (int)floorf(y);
        float fx = x - x0, fy = y - y0, s = 0;
        for (int j = 0; j < 2; j++)
            for (int i = 0; i < 2; i++)
                s += (i ? fx : 1 - fx) * (j ? fy : 1 - fy) * t->px[(wrapi(y0 + j, (int)t->h, t->wt) * t->w + wrapi(x0 + i, (int)t->w, t->ws)) * 4 + c];
        return s / 255.0f;
    }
    float x = u * t->w - 0.5f, y = v * t->h - 0.5f;
    int x0 = (int)floorf(x), y0 = (int)floorf(y);
    float fx = x - x0, fy = y - y0;
    float s = 0;
    for (int j = 0; j < 2; j++)
        for (int i = 0; i < 2; i++) {
            int xx = ((x0 + i) % (int)t->w + (int)t->w) % (int)t->w, yy = ((y0 + j) % (int)t->h + (int)t->h) % (int)t->h;
            float wgt = (i ? fx : 1 - fx) * (j ? fy : 1 - fy);
            s += wgt * t->px[(yy * t->w + xx) * 4 + c];
        }
    return s / 255.0f;
}
static float sample_lin(const Tex* t, float u, float v, int c)
{
    float s = sample(t, u, v, c) * 255.0f;
    int i = (int)s; float f = s - i;
    if (i >= 255) return lin[255];
    return lin[i] + (lin[i + 1] - lin[i]) * f;
}

static void rd(void* p, size_t n, FILE* f) { if (fread(p, 1, n, f) != n) { fprintf(stderr, "skin3: input cut short\n"); exit(1); } }
static void read_tex(Tex* t, FILE* f)
{
    rd(&t->w, 4, f); rd(&t->h, 4, f);
    t->px = NULL; t->moved = 0; t->src = 0;
    if (t->w && t->h) { t->px = malloc((size_t)t->w * t->h * 4); rd(t->px, (size_t)t->w * t->h * 4, f); }
}
static int wrapi(int x, int n, uint32_t mode)
{
    if (mode == 1) return x < 0 ? 0 : x >= n ? n - 1 : x;
    if (mode == 2) { int m = ((x % (2 * n)) + 2 * n) % (2 * n); return m >= n ? 2 * n - 1 - m : m; }
    return ((x % n) + n) % n;
}
static void norm3(float* v) { float n = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]); if (n > 1e-8f) { v[0] /= n; v[1] /= n; v[2] /= n; } }
static float wrapl(const float* n, const float* l) { float d = n[0] * l[0] + n[1] * l[1] + n[2] * l[2]; d = (d + 0.35f) / 1.35f; return d < 0 ? 0 : d; }

/* values carried out from the texels triangles cover to those beside them, 8 texels far; past that, their mean */
static void grow(float* a, int nc, const uint8_t* cov, size_t W, size_t H)
{
    size_t N = W * H, n = 0, nf = 0;
    double mean[4] = { 0 };
    uint8_t* have = malloc(N);
    memcpy(have, cov, N);
    for (size_t i = 0; i < N; i++) if (cov[i]) { n++; for (int c = 0; c < nc; c++) mean[c] += a[i * nc + c]; }
    uint32_t* list = malloc(N * sizeof(uint32_t));
    for (int it = 0; it < 8 && n; it++) {
        nf = 0;
        for (size_t y = 0; y < H; y++)
            for (size_t x = 0; x < W; x++) {
                size_t i = y * W + x;
                if (have[i]) continue;
                if (!((x && have[i - 1]) || (x + 1 < W && have[i + 1]) || (y && have[i - W]) || (y + 1 < H && have[i + W]))) continue;
                float s[4] = { 0 }; int k = 0;
                for (int dy = -1; dy <= 1; dy++)
                    for (int dx = -1; dx <= 1; dx++) {
                        long xx = (long)x + dx, yy = (long)y + dy;
                        if (xx < 0 || yy < 0 || xx >= (long)W || yy >= (long)H || !have[yy * W + xx]) continue;
                        for (int c = 0; c < nc; c++) s[c] += a[(yy * W + xx) * nc + c];
                        k++;
                    }
                for (int c = 0; c < nc; c++) a[i * nc + c] = s[c] / k;
                list[nf++] = (uint32_t)i;
            }
        for (size_t j = 0; j < nf; j++) have[list[j]] = 1;
        if (!nf) break;
    }
    if (n) for (size_t i = 0; i < N; i++) if (!have[i]) for (int c = 0; c < nc; c++) a[i * nc + c] = (float)(mean[c] / n);
    free(have); free(list);
}

/* one sample's shade (and toon lit value) from the surface's normal, tangent and handedness at (u, v) */
static float shade_of(const float* N0, const float* T0, float sign, const Tex* nrm, float u, float v, uint32_t flags,
                      const float* key, const float* fill, float amb, float form, float detail, float ks, float fs, float* lit_out)
{
    float Nn[3] = { N0[0], N0[1], N0[2] }, T[3] = { T0[0], T0[1], T0[2] };
    norm3(Nn);
    float d = T[0] * Nn[0] + T[1] * Nn[1] + T[2] * Nn[2];
    for (int q = 0; q < 3; q++) T[q] -= Nn[q] * d;
    norm3(T);
    float B[3] = { (Nn[1] * T[2] - Nn[2] * T[1]) * sign, (Nn[2] * T[0] - Nn[0] * T[2]) * sign, (Nn[0] * T[1] - Nn[1] * T[0]) * sign };
    float n[3] = { Nn[0], Nn[1], Nn[2] };
    if (nrm->px) {
        float tx = sample(nrm, u, v, 0) * 2 - 1, ty = sample(nrm, u, v, 1) * 2 - 1;
        if (flags & 8) ty = -ty;
        float tz = sqrtf(fmaxf(0, 1 - tx * tx - ty * ty));
        for (int q = 0; q < 3; q++) n[q] = T[q] * tx + B[q] * ty + Nn[q] * tz;
        norm3(n);
    }
    float lg = wrapl(Nn, key), ln = wrapl(n, key), fg = wrapl(n, fill);
    /* (the toon step follows the surface's own smooth normal, over a wide ramp: on the relief-mapped one, the
     * normal map's fine noise crossed its threshold in hard-edged islands, which the game's pictures don't have) */
    float t = (lg - 0.12f) / 0.45f; t = t < 0 ? 0 : t > 1 ? 1 : t; *lit_out = t * t * (3 - 2 * t);
    float s = amb + (1 - amb) * (form * lg + (1 - form));
    s += detail * ks * (ln - lg) + fs * (fg - 0.5f) * 0.3f;
    if (flags & 64) {
        /* (toon (Z-A): no light-direction shadow baked in. Its bodies' UVs are mirrored halves and overlapping parts
         * sharing texels, so a shadow from a fixed light stopped sharply at each island's edge (the hard patches);
         * the game lights the model itself. The lit colours, the AO and the fine relief only) */
        *lit_out = 1.0f;
        s = 1.0f + detail * ks * (ln - lg);
    }
    return s < 0.2f ? 0.2f : s > 1.25f ? 1.25f : s;
}

/* brighter by g as long as that is far from white, then ever less; the hue stays (all channels by one factor) */
static float knee(const float* c, float g)
{
    float x = fmaxf(c[0], fmaxf(c[1], c[2]));
    if (g <= 1 || x <= 1e-5f) return 1;
    const float top = 0.8f; float x0 = top / g, y;
    if (x <= x0) return g;
    if (x >= 1) return 1 / x;
    float t = (x - x0) / (1 - x0), h = 1 - x0, m0 = g * h, m1 = 0.25f * h;   /* (a smooth curve from there to white) */
    if (m0 > 3 * (1 - top)) m0 = 3 * (1 - top);
    y = (2 * t * t * t - 3 * t * t + 1) * top + (t * t * t - 2 * t * t + t) * m0 + (3 * t * t - 2 * t * t * t) + (t * t * t - t * t) * m1;
    return (y > 1 ? 1 : y) / x;
}

/* how much of a texel each colour layer covers, from the masks: a later layer covers an earlier one (Espurr's masks are both
 * full over its body), but where two fade into each other the picture beneath does not show between them, as it did mixed
 * plainly in turn (white bands through Ponyta's flame, white blotches in Gastly's gas: the games' own icons have none).
 * Returns what is left of the picture beneath. */
static float share_of(const float* m, float (*layer)[4], int nl, float* w) {
    float sum = 0, rest = 1;
    for (int k = nl - 1; k >= 0; k--) {
        float v = !layer || layer[k][3] > 0 ? m[k] : 0;
        w[k] = v * rest; rest *= 1 - v; sum += v;
    }
    float b = sum < 1 ? 1 - sum : 0;
    if (rest < 1) { float f = (1 - b) / (1 - rest); for (int k = 0; k < nl; k++) w[k] *= f; }
    return b;
}

/* (flag 256: Z-A draws its metal layers (Mega Skarmory's gold, Mega Aggron's steel) mostly by their reflection probe,
 * which XD's light has nothing of: there a gold multiplied by the light stays one saturated yellow, where Z-A's runs
 * from its dark shadowing colour to pale highlights. The reflection of a studio around it - bright above, a dark band
 * at the horizon, a dim floor - as the battle camera sees it (from the front, 20 degrees up), by the surface's own
 * smooth normal. It depends on the normal's y and z only, so a body's mirrored halves, which share texels, agree.
 * 0: the shadowing colour, 1: the lit colour, above 1 a highlight) */
/* (lower levels, 0.15 at the horizon and 0.45 the floor, left Skarmory's gold dark and olive) */
static const float ENV_HORIZON = 0.3f, ENV_FLOOR = 0.6f;
static float env_of(const float* N0)
{
    float n[3] = { N0[0], N0[1], N0[2] }; norm3(n);
    const float vy = 0.342f, vz = 0.940f;
    float d = n[1] * vy + n[2] * vz;
    float ry = 2 * d * n[1] - vy;
    float t;
    if (ry >= 0.35f) t = 1.0f + 0.3f * (ry - 0.35f) / 0.65f;
    else if (ry >= 0.0f) { float a = ry / 0.35f; a = a * a * (3 - 2 * a); t = ENV_HORIZON + (1.0f - ENV_HORIZON) * a; }
    else if (ry >= -0.35f) { float a = -ry / 0.35f; a = a * a * (3 - 2 * a); t = ENV_HORIZON + (ENV_FLOOR - ENV_HORIZON) * a; }
    else t = ENV_FLOOR;
    return t;
}

/* ---- skin3 cmpr IN OUT: a picture as the console's compressed CMPR (8x8 tiles of four DXT1 blocks) ----
 * IN: u32 w, h, then w*h*4 bytes RGBA, rows bottom up. OUT: u32 n, then n block numbers that hold clear texels or lie past
 * the edge (the caller writes those its own way), then 8 bytes a block.
 * A block has two colours of 5-6-5 bits and the two mixes between them. Smooth skin keeps to one or two colours a block, cut
 * off to 5-6-5: a grey (95, 99, 102) came out (99, 97, 99), reddish, beside blocks that came out greenish (Helioptile's head,
 * Electrode's white half). Here the two colours are moved step by step so that they or their mixes meet the block's own
 * colours, an error of hue counting more than one of light. */
static int R5[32], G6[64];
typedef struct { int a[3], b[3]; uint8_t ix[16]; float e; } Fit;
static float fit_try(const float c[3][16], Fit* f)
{
    float p[4][3];
    for (int q = 0; q < 3; q++) {
        const int* T = q == 1 ? G6 : R5; int x = T[f->a[q]], y = T[f->b[q]];
        p[0][q] = (float)x; p[1][q] = (float)y; p[2][q] = (float)((2 * x + y) / 3); p[3][q] = (float)((x + 2 * y) / 3);
    }
    float d[4][16];
    for (int k = 0; k < 4; k++)
        for (int i = 0; i < 16; i++) {
            float r = c[0][i] - p[k][0], g = c[1][i] - p[k][1], b = c[2][i] - p[k][2], u = r - g, v = b - g, t = r - b;
            d[k][i] = r * r + g * g + b * b + u * u + v * v + 0.5f * t * t;
        }
    float e = 0;
    for (int i = 0; i < 16; i++) { int k = 0; for (int j = 1; j < 4; j++) if (d[j][i] < d[k][i]) k = j; f->ix[i] = (uint8_t)k; e += d[k][i]; }
    return f->e = e;
}
static int near_level(float x, int bits) { int n = (1 << bits) - 1, k = (int)floorf(x * n / 255.0f + 0.5f); return k < 0 ? 0 : k > n ? n : k; }
static void fit_solve(const float c[3][16], Fit* best)
{
    /* (the two colours that best give each texel's, for the mixes chosen) */
    static const float W0[4] = { 1, 0, 2 / 3.f, 1 / 3.f };
    for (int it = 0; it < 4; it++) {
        float aa = 0, bb = 0, ab = 0, A[3] = { 0 }, B[3] = { 0 };
        for (int i = 0; i < 16; i++) { float x = W0[best->ix[i]], y = 1 - x; aa += x * x; bb += y * y; ab += x * y; for (int q = 0; q < 3; q++) { A[q] += x * c[q][i]; B[q] += y * c[q][i]; } }
        float det = aa * bb - ab * ab;
        if (det < 1e-6f) return;
        Fit t;
        for (int q = 0; q < 3; q++) { t.a[q] = near_level((A[q] * bb - B[q] * ab) / det, q == 1 ? 6 : 5); t.b[q] = near_level((B[q] * aa - A[q] * ab) / det, q == 1 ? 6 : 5); }
        if (fit_try(c, &t) >= best->e) return;
        *best = t;
    }
}
static void fit_walk(const float c[3][16], Fit* best)
{
    /* (one step up or down for each number of either colour, or for both at once) */
    for (int it = 0; it < 6 && best->e > 8; it++) {
        float was = best->e;
        for (int q = 0; q < 3; q++) {
            int top = q == 1 ? 63 : 31;
            static const int S[8][2] = { {1,0}, {-1,0}, {0,1}, {0,-1}, {1,-1}, {-1,1}, {1,1}, {-1,-1} };
            for (int k = 0; k < 8; k++) {
                Fit t = *best; t.a[q] += S[k][0]; t.b[q] += S[k][1];
                if (t.a[q] < 0 || t.b[q] < 0 || t.a[q] > top || t.b[q] > top) continue;
                if (fit_try(c, &t) < best->e) *best = t;
            }
        }
        if (best->e >= was) break;
    }
}
static void fit_block(const uint8_t* px, uint8_t* out)
{
    float c[3][16], m[3] = { 0, 0, 0 }, C[6] = { 0 }, ax[3] = { 1, 1, 1 }, lo[3] = { 255, 255, 255 }, hi[3] = { 0, 0, 0 };
    for (int i = 0; i < 16; i++) for (int q = 0; q < 3; q++) { float x = px[i * 4 + q]; c[q][i] = x; m[q] += x / 16; lo[q] = fminf(lo[q], x); hi[q] = fmaxf(hi[q], x); }
    for (int i = 0; i < 16; i++) { float r = c[0][i] - m[0], g = c[1][i] - m[1], b = c[2][i] - m[2]; C[0] += r * r; C[1] += r * g; C[2] += r * b; C[3] += g * g; C[4] += g * b; C[5] += b * b; }
    for (int it = 0; it < 8; it++) {
        float x = C[0] * ax[0] + C[1] * ax[1] + C[2] * ax[2], y = C[1] * ax[0] + C[3] * ax[1] + C[4] * ax[2], z = C[2] * ax[0] + C[4] * ax[1] + C[5] * ax[2];
        float t = fmaxf(fabsf(x), fmaxf(fabsf(y), fabsf(z))); if (t < 1e-9f) t = 1;
        ax[0] = x / t; ax[1] = y / t; ax[2] = z / t;
    }
    int il = 0, ih = 0; float vl = 1e9f, vh = -1e9f;
    for (int i = 0; i < 16; i++) { float v = (c[0][i] - m[0]) * ax[0] + (c[1][i] - m[1]) * ax[1] + (c[2][i] - m[2]) * ax[2]; if (v < vl) { vl = v; il = i; } if (v > vh) { vh = v; ih = i; } }
    Fit best;
    for (int q = 0; q < 3; q++) { best.a[q] = near_level(c[q][ih], q == 1 ? 6 : 5); best.b[q] = near_level(c[q][il], q == 1 ? 6 : 5); }
    fit_try(c, &best); fit_solve(c, &best); fit_walk(c, &best);
    float wide = fmaxf(hi[0] - lo[0], fmaxf(hi[1] - lo[1], hi[2] - lo[2]));
    if (wide <= 24 && best.e > 8) {
        /* (all but one colour: its mix hit as near as can be, then from there) */
        Fit t;
        for (int q = 0; q < 3; q++) {
            const int* T = q == 1 ? G6 : R5; int top = q == 1 ? 63 : 31, k = near_level(m[q], q == 1 ? 6 : 5); float e = 1e9f;
            for (int a = k - 1; a <= k + 1; a++) for (int b = a - 2; b <= a + 2; b++) {
                if (a < 0 || b < 0 || a > top || b > top) continue;
                float d = fabsf((2 * T[a] + T[b]) / 3 - m[q]) + 0.02f * abs(a - b);
                if (d < e) { e = d; t.a[q] = a; t.b[q] = b; }
            }
        }
        fit_try(c, &t); fit_walk(c, &t);
        if (t.e < best.e) best = t;
    }
    if (best.e > 24 * 24 * 3 * 16) {
        /* (an edge between three or more colours: the pairs of its commonest ones too) */
        int n = 0, num[16]; uint8_t un[16][3];
        for (int i = 0; i < 16; i++) { int j = 0; for (; j < n; j++) if (!memcmp(un[j], px + i * 4, 3)) break; if (j == n) { memcpy(un[n], px + i * 4, 3); num[n++] = 0; } num[j]++; }
        for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) if (num[j] > num[i]) {
            int t = num[i]; num[i] = num[j]; num[j] = t;
            uint8_t u[3]; memcpy(u, un[i], 3); memcpy(un[i], un[j], 3); memcpy(un[j], u, 3);
        }
        if (n > 8) n = 8;
        for (int i = 0; i < n; i++) for (int j = i + 1; j < n; j++) {
            Fit t; for (int q = 0; q < 3; q++) { t.a[q] = near_level(un[i][q], q == 1 ? 6 : 5); t.b[q] = near_level(un[j][q], q == 1 ? 6 : 5); }
            if (fit_try(c, &t) < best.e) { fit_solve(c, &t); best = t; }
        }
    }
    uint32_t a = (uint32_t)(best.a[0] << 11 | best.a[1] << 5 | best.a[2]), b = (uint32_t)(best.b[0] << 11 | best.b[1] << 5 | best.b[2]), bits = 0;
    static const uint8_t turn[4] = { 1, 0, 3, 2 };
    for (int i = 0; i < 16; i++) bits = bits << 2 | (a == b ? 0 : a < b ? turn[best.ix[i]] : best.ix[i]);
    if (a < b) { uint32_t t = a; a = b; b = t; }
    uint8_t o[8] = { a >> 8, a & 255, b >> 8, b & 255, bits >> 24, bits >> 16 & 255, bits >> 8 & 255, bits & 255 };
    memcpy(out, o, 8);
}
static int cmpr_main(const char* in, const char* to)
{
    FILE* f = fopen(in, "rb"); uint32_t w, h;
    if (!f) { perror(in); return 1; }
    rd(&w, 4, f); rd(&h, 4, f);
    uint8_t* px = malloc((size_t)w * h * 4); rd(px, (size_t)w * h * 4, f); fclose(f);
    for (int i = 0; i < 32; i++) R5[i] = i << 3 | i >> 2;
    for (int i = 0; i < 64; i++) G6[i] = i << 2 | i >> 4;
    uint32_t tw = (w + 7) / 8, th = (h + 7) / 8, n = tw * th * 4, left = 0;
    uint8_t* out = calloc(n, 8); uint32_t* skip = malloc((size_t)n * 4 + 4);
    enum { SLOTS = 1 << 16 };                                        /* (blocks seen before) */
    struct { uint8_t px[64], done[8]; int used; }* seen = calloc(SLOTS, sizeof *seen);
    for (uint32_t k = 0; k < n; k++) {
        uint32_t x0 = k / 4 % tw * 8 + (k & 1) * 4, y0 = k / 4 / tw * 8 + (k >> 1 & 1) * 4; uint8_t b[64]; int ok = x0 + 4 <= w && y0 + 4 <= h;
        if (ok) for (int j = 0; j < 4; j++) memcpy(b + j * 16, px + ((size_t)(h - 1 - y0 - j) * w + x0) * 4, 16);
        if (ok) for (int i = 0; i < 16; i++) { if (b[i * 4 + 3] < 128) ok = 0; b[i * 4 + 3] = 255; }
        if (!ok) { skip[left++] = k; continue; }
        uint32_t hash = 2166136261u; for (int i = 0; i < 64; i++) hash = (hash ^ b[i]) * 16777619u;
        hash = (hash ^ hash >> 16) & (SLOTS - 1);
        if (seen[hash].used && !memcmp(seen[hash].px, b, 64)) { memcpy(out + (size_t)k * 8, seen[hash].done, 8); continue; }
        fit_block(b, out + (size_t)k * 8);
        memcpy(seen[hash].px, b, 64); memcpy(seen[hash].done, out + (size_t)k * 8, 8); seen[hash].used = 1;
    }
    FILE* g = fopen(to, "wb"); if (!g) { perror(to); return 1; }
    fwrite(&left, 4, 1, g); fwrite(skip, 4, left, g); fwrite(out, 8, n, g); fclose(g);
    return 0;
}

int main(int argc, char** argv)
{
    if (argc > 3 && !strcmp(argv[1], "cmpr")) return cmpr_main(argv[2], argv[3]);
    if (argc < 3) { fprintf(stderr, "usage: skin3 IN OUT\n"); return 2; }
    for (int i = 0; i < 256; i++) { float c = i / 255.0f; lin[i] = c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
    FILE* f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    uint32_t magic, ow, oh, W, H, flags;
    rd(&magic, 4, f); rd(&ow, 4, f); rd(&oh, 4, f); rd(&W, 4, f); rd(&H, 4, f); rd(&flags, 4, f);
    float key[3], ks, fs, amb, detail, form, aos, uvt[4], layer[5][4] = {{0}}, emis[6][4] = {{0}};
    rd(key, 12, f); rd(&ks, 4, f); rd(&fs, 4, f); rd(&amb, 4, f); rd(&detail, 4, f); rd(&form, 4, f); rd(&aos, 4, f);
    rd(uvt, 16, f); uint32_t wrap[2]; rd(wrap, 8, f); rd(layer, 64, f); rd(emis, 80, f);
    float shadow[6][4] = {{0}};
    if (flags & 64) rd(shadow, 80, f);
    /* (flag 128: the normal map has a UV transform of its own (Z-A's UVScaleOffsetNormal; its bodies' colour maps are
     * mirrored halves, UVScaleOffset 2,1, their normal maps not); it is sampled at the mesh's UV through it) */
    float nuvt[4] = { 0, 0, 0, 0 };
    if (flags & 128) rd(nuvt, 16, f);
    float metal[5] = { 0, 0, 0, 0, 0 };
    if ((flags & 256) && (flags & 64)) rd(metal, 16, f); else flags &= ~256u;
    float scale[5] = { 1, 1, 1, 1, 1 }, ptr[7][4], basec[4] = { 1, 1, 1, 1 }, spotcos = 1, spotc[4] = { 0 };
    uint32_t pwr[7][2] = {{0}}, mode = 4, ngrp = 0;
    uint8_t* grp = NULL;
    int ext = (flags & 1024) != 0;
    if (ext) {
        rd(scale, 20, f); rd(ptr, sizeof ptr, f); rd(pwr, sizeof pwr, f);
        rd(layer[4], 16, f); rd(emis[5], 16, f); rd(shadow[5], 16, f); rd(&metal[4], 4, f);
        rd(&mode, 4, f); rd(basec, 16, f); rd(&spotcos, 4, f); rd(spotc, 16, f); rd(&ngrp, 4, f);
        if (ngrp) { grp = malloc((size_t)ngrp * 20); rd(grp, (size_t)ngrp * 20, f); }
    }
    int VS = ext ? 11 : 9;
    uint32_t space = 0, src[8] = { 0 }, pwr2[2] = { 0 };
    float ptr2[4], inner[4] = { 0 };
    if (ext) { rd(&space, 4, f); rd(src, sizeof src, f); rd(ptr2, sizeof ptr2, f); rd(pwr2, sizeof pwr2, f); rd(inner, 16, f); }
    float lift = 1, own_[6] = { 1, 1, 1, 1, 1, 1 };
    if (flags & 4096) { rd(&lift, 4, f); rd(own_, 24, f); }
    float behind[3] = { 0, 0, 0 }; uint32_t how = 0; int fit = ext && (flags & 8192) != 0;
    if (fit) { rd(behind, 12, f); rd(&how, 4, f); }
    Tex alb, msk, nrm, ao, emt, op1, coat, alb2;
    memset(&op1, 0, sizeof op1); memset(&coat, 0, sizeof coat); memset(&alb2, 0, sizeof alb2);
    read_tex(&alb, f); read_tex(&msk, f); read_tex(&nrm, f); read_tex(&ao, f); read_tex(&emt, f);
    if (ext) {
        read_tex(&op1, f); read_tex(&coat, f);
        Tex* all[7] = { &alb, &msk, &nrm, &ao, &emt, &op1, &coat };
        for (int i = 0; i < 7; i++) {
            memcpy(all[i]->t, ptr[i], 16); all[i]->ws = pwr[i][0]; all[i]->wt = pwr[i][1];
            all[i]->moved = !(ptr[i][0] == 1 && ptr[i][1] == 1 && ptr[i][2] == 0 && ptr[i][3] == 0) || pwr[i][0] || pwr[i][1];
            all[i]->src = (int)src[i];
        }
        read_tex(&alb2, f);
        memcpy(alb2.t, ptr2, 16); alb2.ws = pwr2[0]; alb2.wt = pwr2[1]; alb2.moved = 1; alb2.src = (int)src[7];
    }
    uint32_t ntri; rd(&ntri, 4, f);
    float* tri = malloc((size_t)ntri * 3 * VS * 4 + 4);
    rd(tri, (size_t)ntri * 3 * VS * 4, f);
    fclose(f);
    norm3(key);
    float fill[3] = { 0.0f, -0.2f, 1.0f }; norm3(fill);

    /* ---- the mesh in UV space: each texel's normal, tangent (and its sign) ---- */
    size_t N = (size_t)W * H;
    float* geo = calloc(N * 7, sizeof(float));
    uint8_t* cov = calloc(N, 1);
    /* (every triangle that covers a texel adds its shade: where UVs overlap (mirrored halves, repeated parts, as
     * Z-A's bodies have) the texel takes their average, not the last one drawn, whose edges were hard patches) */
    float* shsum = calloc(N, sizeof(float));
    float* ltsum = calloc(N, sizeof(float));
    uint16_t* cnt = calloc(N, sizeof(uint16_t));
    float* envsum = (flags & 256) ? calloc(N, sizeof(float)) : NULL;
    float* spotm = (mode & 8) && ngrp ? calloc(N, sizeof(float)) : NULL;
    uint32_t gi = 0;
    /* (textures the mesh places itself: read per triangle, the mean kept per texel) */
    struct { Tex* t; int nc, linear; float* a; } own[6] = {
        { &alb, 4, 1, NULL }, { &msk, 4, 0, NULL }, { &ao, 1, 0, NULL }, { &emt, 3, 1, NULL }, { &op1, 1, 0, NULL }, { &alb2, 3, 1, NULL } };
    uint16_t* ocnt = NULL;
    for (int i = 0; i < 6; i++) if (own[i].t->px && own[i].t->src) { own[i].a = calloc(N * own[i].nc, sizeof(float)); if (!ocnt) ocnt = calloc(N, sizeof(uint16_t)); }
    int U = space ? 9 : 0;   /* (where the baked space's UV lies in a vertex) */
    for (uint32_t t = 0; t < ntri; t++) {
        float spot[3] = { 0, 1, 0 };
        if (spotm) { while (gi + 1 < ngrp && t >= *(uint32_t*)(grp + gi * 20)) gi++; memcpy(spot, grp + gi * 20 + 4, 12); memcpy(&spotcos, grp + gi * 20 + 16, 4); }
        float* v[3] = { tri + (size_t)t * 3 * VS, tri + ((size_t)t * 3 + 1) * VS, tri + ((size_t)t * 3 + 2) * VS };
        float px[3], py[3];
        for (int k = 0; k < 3; k++) { px[k] = (v[k][U] * uvt[0] + uvt[2]) * W; py[k] = (v[k][U + 1] * uvt[1] + uvt[3]) * H; }
        float minx = fminf(px[0], fminf(px[1], px[2])), maxx = fmaxf(px[0], fmaxf(px[1], px[2]));
        float miny = fminf(py[0], fminf(py[1], py[2])), maxy = fmaxf(py[0], fmaxf(py[1], py[2]));
        if (maxx - minx > 4.0f * W || maxy - miny > 4.0f * H) continue;
        float area = (px[1] - px[0]) * (py[2] - py[0]) - (px[2] - px[0]) * (py[1] - py[0]);
        if (fabsf(area) < 1e-9f) continue;
        for (int y = (int)floorf(miny); y <= (int)ceilf(maxy); y++)
            for (int x = (int)floorf(minx); x <= (int)ceilf(maxx); x++) {
                float cx = x + 0.5f, cy = y + 0.5f;
                float b0 = ((px[1] - cx) * (py[2] - cy) - (px[2] - cx) * (py[1] - cy)) / area;
                float b1 = ((px[2] - cx) * (py[0] - cy) - (px[0] - cx) * (py[2] - cy)) / area;
                float b2 = 1 - b0 - b1;
                const float e = -0.02f;
                if (b0 < e || b1 < e || b2 < e) continue;
                int xx = wrapi(x, (int)W, wrap[0]), yy = wrapi(y, (int)H, wrap[1]);
                float* g = geo + ((size_t)yy * W + xx) * 7;
                for (int c = 0; c < 3; c++) {
                    g[c] = b0 * v[0][2 + c] + b1 * v[1][2 + c] + b2 * v[2][2 + c];
                    g[3 + c] = b0 * v[0][5 + c] + b1 * v[1][5 + c] + b2 * v[2][5 + c];
                }
                g[6] = v[0][8] < 0 ? -1.0f : 1.0f;
                cov[(size_t)yy * W + xx] = 1;
                if (ocnt && ocnt[(size_t)yy * W + xx] < 65535) {
                    size_t ii = (size_t)yy * W + xx;
                    ocnt[ii]++;
                    for (int q = 0; q < 6; q++) if (own[q].a) {
                        int o = own[q].t->src == 2 ? 9 : 0;
                        float mu = b0 * v[0][o] + b1 * v[1][o] + b2 * v[2][o], mv = b0 * v[0][o + 1] + b1 * v[1][o + 1] + b2 * v[2][o + 1];
                        for (int c = 0; c < own[q].nc; c++)
                            own[q].a[ii * own[q].nc + c] += own[q].linear && c < 3 ? sample_lin(own[q].t, mu, mv, c) : sample(own[q].t, mu, mv, c);
                    }
                }
                if (spotm) {
                    float Nn[3] = { g[0], g[1], g[2] }, Tn[3] = { g[3], g[4], g[5] }, n[3];
                    norm3(Nn);
                    float d = Tn[0] * Nn[0] + Tn[1] * Nn[1] + Tn[2] * Nn[2];
                    for (int q = 0; q < 3; q++) Tn[q] -= Nn[q] * d;
                    norm3(Tn);
                    float Bn[3] = { (Nn[1] * Tn[2] - Nn[2] * Tn[1]) * g[6], (Nn[2] * Tn[0] - Nn[0] * Tn[2]) * g[6], (Nn[0] * Tn[1] - Nn[1] * Tn[0]) * g[6] };
                    float cu = (xx + 0.5f) / W, cv = (yy + 0.5f) / H;
                    float tx = coat.px ? sample(&coat, cu, cv, 0) * 2 - 1 : 0, ty = coat.px ? sample(&coat, cu, cv, 1) * 2 - 1 : 0, tz = sqrtf(fmaxf(0, 1 - tx * tx - ty * ty));
                    for (int q = 0; q < 3; q++) n[q] = Tn[q] * tx + Bn[q] * ty + Nn[q] * tz;
                    norm3(n);
                    float a = acosf(fmaxf(-1, fminf(1, n[0] * spot[0] + n[1] * spot[1] + n[2] * spot[2]))), r = acosf(spotcos);
                    float m = (r - a) / (r * 0.25f) + 0.5f; m = m < 0 ? 0 : m > 1 ? 1 : m;
                    if (m > spotm[(size_t)yy * W + xx]) spotm[(size_t)yy * W + xx] = m;
                }
                if (flags & 1) {
                    float nu = (xx + 0.5f) / W, nv = (yy + 0.5f) / H;
                    if (flags & 128) {
                        float mu = b0 * v[0][0] + b1 * v[1][0] + b2 * v[2][0], mv = b0 * v[0][1] + b1 * v[1][1] + b2 * v[2][1];
                        nu = mu * nuvt[0] + nuvt[2]; nv = mv * nuvt[1] + nuvt[3];
                    }
                    if (nrm.src) {
                        int o = nrm.src == 2 ? 9 : 0;
                        nu = b0 * v[0][o] + b1 * v[1][o] + b2 * v[2][o]; nv = b0 * v[0][o + 1] + b1 * v[1][o + 1] + b2 * v[2][o + 1];
                    }
                    float l, sh = shade_of(g, g + 3, g[6], &nrm, nu, nv, flags, key, fill, amb, form, detail, ks, fs, &l);
                    size_t ii = (size_t)yy * W + xx;
                    shsum[ii] += sh; ltsum[ii] += l; if (cnt[ii] < 65535) cnt[ii]++;
                    if (envsum) envsum[ii] += env_of(g);
                }
            }
    }
    size_t covered = 0;
    for (size_t i = 0; i < N; i++) covered += cov[i];
    for (int q = 0; q < 6; q++) if (own[q].a) {
        int nc = own[q].nc;
        for (size_t i = 0; i < N; i++) if (ocnt[i]) for (int c = 0; c < nc; c++) own[q].a[i * nc + c] /= ocnt[i];
        grow(own[q].a, nc, cov, W, H);
    }
    const float *oalb = own[0].a, *omsk = own[1].a, *oao = own[2].a, *oemt = own[3].a, *oop1 = own[4].a, *oalb2 = own[5].a;

    /* ---- each texel: colour, shade, glow ---- */
    float* col = malloc(N * 3 * sizeof(float));
    float* shade = malloc(N * sizeof(float));
    float* glow = calloc(N * 3, sizeof(float));
    float* shc = (flags & 64) ? malloc(N * 3 * sizeof(float)) : NULL;
    float* lit = (flags & 64) ? malloc(N * sizeof(float)) : NULL;
    if (lit) for (size_t i = 0; i < N; i++) lit[i] = 0.75f;
    float* mw = envsum ? calloc(N, sizeof(float)) : NULL;   /* (each texel's metal weight, by its layers' masks) */
    float* env = envsum ? malloc(N * sizeof(float)) : NULL;
    /* (each texel's shadow hue: its metal layers' shadowing colours over their brightest channel (Skarmory's gold
     * 1, 0.64, 0.49: an orange-brown; a grey steel's 1, 1, 1: none), mixed by their masks) */
    float* tint = envsum ? malloc(N * 3 * sizeof(float)) : NULL;
    uint8_t* alpha = malloc(N);
    /* (a normal or occlusion map larger than the colours makes the working size larger than the picture written. The colours are
     * read once for each texel written, at its middle: read at every working texel and averaged, they came out softened as if
     * enlarged and made small again, and lost a tenth to a quarter of every edge. Those larger than the picture are averaged.) */
    uint32_t bx = ow && W > ow ? W / ow : 1, by = oh && H > oh ? H / oh : 1;
    int sharp[6]; Tex* cols[6] = { &alb, &msk, &ao, &emt, &op1, &alb2 };
    for (int q = 0; q < 6; q++) sharp[q] = cols[q]->px && cols[q]->w * (cols[q]->moved ? fabsf(cols[q]->t[0]) : 1) <= ow && cols[q]->h * (cols[q]->moved ? fabsf(cols[q]->t[1]) : 1) <= oh;
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            size_t i = (size_t)y * W + x;
            float u = (x + 0.5f) / W, v = (y + 0.5f) / H, um = (x / bx * bx + bx * 0.5f) / W, vm = (y / by * by + by * 0.5f) / H;
            float base[3] = { 1, 1, 1 }, c[3];
            alpha[i] = 255;
            if (oalb) { for (int k = 0; k < 3; k++) base[k] = oalb[i * 4 + k]; alpha[i] = (uint8_t)(oalb[i * 4 + 3] * 255 + 0.5f); }
            else if (alb.px) {
                for (int k = 0; k < 3; k++) base[k] = sample_lin(&alb, sharp[0] ? um : u, sharp[0] ? vm : v, k);
                alpha[i] = (uint8_t)(sample(&alb, sharp[0] ? um : u, sharp[0] ? vm : v, 3) * 255 + 0.5f);
            }
            memcpy(c, base, sizeof c);
            if (ext) {
                /* (BaseColor is the colour under the layers: they cover it, each its colour times the picture) */
                for (int k = 0; k < 3; k++) c[k] *= basec[k] * own_[0];
                alpha[i] = (mode & 4) ? (uint8_t)(fminf(255, alpha[i] * basec[3]) + 0.5f) : 255;
                if (inner[3] > 0) {
                    for (int k = 0; k < 3; k++) c[k] += inner[3] * inner[k] * (oalb2 ? oalb2[i * 3 + k] : alb2.px ? sample_lin(&alb2, sharp[5] ? um : u, sharp[5] ? vm : v, k) : 1.0f);
                    if (mode & 16) { float mx = fmaxf(c[0], fmaxf(c[1], c[2])); if (mx > 0.96f) for (int k = 0; k < 3; k++) c[k] *= 0.96f / mx; }
                }
            }
            float cs[3], c0[3] = { c[0], c[1], c[2] };
            for (int q = 0; q < 3; q++) cs[q] = c[q] * (shadow[0][3] > 0 ? shadow[0][q] : 1.0f);
            float m[5] = { 0, 0, 0, 0, 0 };
            int nl = ext && op1.px ? 5 : 4;
            if ((flags & 16) && msk.px)
                for (int k = 0; k < nl; k++) {
                    m[k] = k < 4 ? (omsk ? omsk[i * 4 + k] : sample(&msk, sharp[1] ? um : u, sharp[1] ? vm : v, k)) : oop1 ? oop1[i] : sample(&op1, sharp[4] ? um : u, sharp[4] ? vm : v, 0);
                    if (ext) { m[k] *= scale[k]; m[k] = m[k] > 1 ? 1 : m[k] < 0 ? 0 : m[k]; }
                }
            if ((flags & 16) && msk.px) {
                float w[5], b = share_of(m, layer, nl, w), s0[3] = { cs[0], cs[1], cs[2] };
                for (int q = 0; q < 3; q++) { c[q] = b * c0[q]; cs[q] = b * s0[q]; }
                for (int k = 0; k < nl; k++) if (w[k] > 0) {
                    const float* sc = shadow[1 + k][3] > 0 ? shadow[1 + k] : layer[k];
                    for (int q = 0; q < 3; q++) { float z = (mode & 32) || (k == 4 && (mode & 128)) ? 1.0f : base[q]; c[q] += w[k] * own_[1 + k] * layer[k][q] * z; cs[q] += w[k] * sc[q] * z; }
                }
            }
            if ((flags & 512) && (flags & 16) && msk.px) {
                /* (eyes: where two layers meet, the mask's anti-aliased edge leaves part of the plain albedo showing
                 * (some of it is left); magnified, that is a white ring between the pupil and
                 * the iris (Dachsbun's hollow eyes, Capsakid's rings). Where the layers cover at least half, the
                 * albedo's share is taken out and the layers fill the texel) */
                float w[5], P = share_of(m, layer, nl, w);
                if (P > 1e-4f && P <= 0.5f)
                    for (int q = 0; q < 3; q++) c[q] = (c[q] - P * c0[q]) / (1 - P);
            }
            if (flags & 64) memcpy(shc + i * 3, cs, sizeof cs);
            if (mw) {
                float tw = 0, tc[3] = { 0, 0, 0 }, ws[5];
                share_of(m, layer, nl, ws);   /* (a layer that covers a metal one hides its shine: Mega Metagross's black sockets) */
                for (int k = 0; k < nl; k++) if (layer[k][3] > 0) {
                    float w = metal[k] * ws[k];
                    if (w <= 0) continue;
                    mw[i] += w;
                    const float *sc = shadow[1 + k][3] > 0 ? shadow[1 + k] : layer[k], *lc = layer[k];
                    float mx = fmaxf(sc[0], fmaxf(sc[1], sc[2])), hi = fmaxf(lc[0], fmaxf(lc[1], lc[2])), lo = fminf(lc[0], fminf(lc[1], lc[2]));
                    float hue = hi > 1e-4f ? fminf(1, 2.5f * (1 - lo / hi)) : 0;   /* (silver stays silver in its dark bands: Alakazam's spoons) */
                    for (int q = 0; q < 3; q++) tc[q] += w * (mx > 1e-4f ? 1 + (sc[q] / mx - 1) * hue : 1.0f);
                    tw += w;
                }
                for (int q = 0; q < 3; q++) tint[i * 3 + q] = tw > 0 ? tc[q] / tw : 1.0f;
            }
            if ((flags & 2) && ao.px) {
                float a = oao ? oao[i] : sample(&ao, sharp[2] ? um : u, sharp[2] ? vm : v, 0);
                for (int q = 0; q < 3; q++) c[q] *= 1 - aos + aos * a;
            }
            memcpy(col + i * 3, c, sizeof c);
            if (ext && (flags & 4)) {
                /* (the glow is mixed by the masks in turn, as the colours are: a layer that does not glow covers one that
                 * does. Glow brighter than white keeps its hue, a little of it going to white, as the games' bloom shows) */
                float g[3] = { 0, 0, 0 }, a = 0;
                if (emis[0][3] > 0) {
                    const Tex* esrc = emt.px ? &emt : NULL;
                    float mx = 0;
                    for (int q = 0; q < 3; q++) {
                        float z = oemt ? oemt[i * 3 + q] : esrc ? sample_lin(esrc, sharp[3] ? um : u, sharp[3] ? vm : v, q) : c0[q];
                        g[q] = emis[0][3] * emis[0][q] * z;
                        if (z > mx) mx = z;
                    }
                    a = emis[0][3] * mx;
                }
                float w[5], b = share_of(m, NULL, nl, w);
                a *= b; for (int q = 0; q < 3; q++) g[q] *= b;
                for (int k = 0; k < nl; k++) if (w[k] > 0) {
                    for (int q = 0; q < 3; q++) g[q] += w[k] * emis[1 + k][3] * emis[1 + k][q];
                    a += w[k] * emis[1 + k][3];
                }
                float mx = fmaxf(g[0], fmaxf(g[1], g[2]));
                if (mx > 1 && !(mode & 64)) { float w = fminf(0.3f, 0.12f * (mx - 1)); for (int q = 0; q < 3; q++) g[q] = g[q] / mx * (1 - w) + w; }
                else if (mx > 1) for (int q = 0; q < 3; q++) g[q] = g[q] > 1 ? 1 : g[q];   /* (as a screen cuts it: orange fire turns yellow, never pink) */
                a = a > 1 ? 1 : a;
                if (mode & 1) for (int q = 0; q < 3; q++) { col[i * 3 + q] *= 1 - a; if (shc) shc[i * 3 + q] *= 1 - a; }
                for (int q = 0; q < 3; q++) glow[i * 3 + q] = g[q];
            } else
            if (flags & 4) {
                float e0 = emis[0][3];
                if (e0 > 0) {
                    const Tex* src = emt.px ? &emt : alb.px ? &alb : NULL;
                    for (int q = 0; q < 3; q++) glow[i * 3 + q] += e0 * emis[0][q] * (src ? sample_lin(src, sharp[src == &emt ? 3 : 0] ? um : u, sharp[src == &emt ? 3 : 0] ? vm : v, q) : 1);
                }
                for (int k = 0; k < 4; k++)
                    if (emis[1 + k][3] > 0 && m[k] > 0)
                        for (int q = 0; q < 3; q++) glow[i * 3 + q] += emis[1 + k][3] * emis[1 + k][q] * m[k];
            }
            if (lift > 1) {
                float* a = col + i * 3; float* e = glow + i * 3;
                if (flags & 512) for (int q = 0; q < 3; q++) { a[q] += e[q]; e[q] = 0; }
                float f = knee(a, lift);
                for (int q = 0; q < 3; q++) a[q] *= f;
            }
            shade[i] = -1;
            if ((flags & 1) && cnt[i]) {
                shade[i] = shsum[i] / cnt[i];
                if (lit) lit[i] = ltsum[i] / cnt[i];
            }
            if (env) env[i] = cnt[i] ? envsum[i] / cnt[i] : -1.0f;
        }
    /* (the texels no triangle covers: their neighbours' shade, grown out; past that the average) */
    double sum = 0; size_t n = 0;
    for (size_t i = 0; i < N; i++) if (shade[i] >= 0) { sum += shade[i]; n++; }
    float avg = n ? (float)(sum / n) : 1.0f;
    if (flags & 1) {
        float* tmp = malloc(N * sizeof(float));
        for (int it = 0; it < 6; it++) {
            memcpy(tmp, shade, N * sizeof(float));
            for (uint32_t y = 0; y < H; y++)
                for (uint32_t x = 0; x < W; x++) {
                    size_t i = (size_t)y * W + x;
                    if (shade[i] >= 0) continue;
                    float s = 0; int k = 0;
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) {
                            int xx = (int)x + dx, yy = (int)y + dy;
                            if (xx < 0 || yy < 0 || xx >= (int)W || yy >= (int)H) continue;
                            float t = shade[(size_t)yy * W + xx];
                            if (t >= 0) { s += t; k++; }
                        }
                    if (k) tmp[i] = s / k;
                }
            memcpy(shade, tmp, N * sizeof(float));
        }
        free(tmp);
    }
    if (env) {   /* (the reflection grown out the same way: a fixed value there was a bright rim round each island) */
        float* tmp = malloc(N * sizeof(float));
        double es = 0; size_t en = 0;
        for (size_t i = 0; i < N; i++) if (env[i] >= 0) { es += env[i]; en++; }
        for (int it = 0; it < 8; it++) {
            memcpy(tmp, env, N * sizeof(float));
            for (uint32_t y = 0; y < H; y++)
                for (uint32_t x = 0; x < W; x++) {
                    size_t i = (size_t)y * W + x;
                    if (env[i] >= 0) continue;
                    float sm = 0; int k = 0;
                    for (int dy = -1; dy <= 1; dy++)
                        for (int dx = -1; dx <= 1; dx++) {
                            int xx = (int)x + dx, yy = (int)y + dy;
                            if (xx < 0 || yy < 0 || xx >= (int)W || yy >= (int)H) continue;
                            float t = env[(size_t)yy * W + xx];
                            if (t >= 0) { sm += t; k++; }
                        }
                    if (k) tmp[i] = sm / k;
                }
            memcpy(env, tmp, N * sizeof(float));
        }
        for (size_t i = 0; i < N; i++) if (env[i] < 0) env[i] = en ? (float)(es / en) : 0.75f;
        free(tmp);
    }
    /* ---- out, box-filtered from the work size ---- */
    uint8_t* out = malloc((size_t)ow * oh * 4);
    uint32_t fx = W / ow ? W / ow : 1, fy = H / oh ? H / oh : 1;
    double gl = 0, all_ = 0;   /* (how much of what the covered texels show is their own glow) */
    for (size_t i = 0; i < N; i++) if (cov[i]) {
        float s = (flags & 1) ? (shade[i] >= 0 ? shade[i] : avg) : 1.0f, e = .2126f * glow[i * 3] + .7152f * glow[i * 3 + 1] + .0722f * glow[i * 3 + 2];
        gl += e; all_ += e + s * (.2126f * col[i * 3] + .7152f * col[i * 3 + 1] + .0722f * col[i * 3 + 2]);
    }
    for (uint32_t y = 0; y < oh; y++)
        for (uint32_t x = 0; x < ow; x++) {
            float acc[4] = { 0, 0, 0, 0 };
            for (uint32_t j = 0; j < fy; j++)
                for (uint32_t i = 0; i < fx; i++) {
                    size_t k = (size_t)(y * fy + j) * W + (x * fx + i);
                    float s = (flags & 1) ? (shade[k] >= 0 ? shade[k] : avg) : 1.0f;
                    float tl = 1.0f;
                    if (shc) { tl = (shade[k] >= 0 && cov[k]) ? lit[k] : 0.75f; s = 1.0f + (s - 1.0f) * 0.35f; }
                    for (int q = 0; q < 3; q++) {
                        float cc = shc ? shc[k * 3 + q] + (col[k * 3 + q] - shc[k * 3 + q]) * (0.45f + 0.55f * tl) : col[k * 3 + q];
                        if (env && mw[k] > 0) {
                            float e = env[k], w = mw[k] > 1 ? 1 : mw[k];
                            float lo = e < 1 ? e : 1, hi = e > 1 ? e - 1 : 0;
                            /* (the lit colour darkened to 0.35 where it reflects the dark band, and turned to its
                             * shadow's hue there: Skarmory's gold goes orange-brown, not olive) */
                            float hue = tint[k * 3 + q] + (1.0f - tint[k * 3 + q]) * lo;
                            float mc = col[k * 3 + q] * hue * (0.35f + 0.65f * lo);
                            float mb = fmaxf(col[k * 3], fmaxf(col[k * 3 + 1], col[k * 3 + 2])) * 5.0f;
                            mc += (1.0f - mc) * hi * (mb < 1 ? mb : 1);   /* (the highlight: towards white; black shines little: Aron's eye sockets) */
                            cc += (mc - cc) * w;
                        }
                        float v = (flags & 32) ? s * 0.5f : cc * s + glow[k * 3 + q];
                        if (spotm) v += (spotc[q] - v) * spotm[k] * spotc[3];
                        if (fit) v *= alpha[k] / 255.0f;   /* (a clear part's glow is as clear as it is: Cosmoem's clouds, Palafin's visor) */
                        acc[q] += v;
                    }
                    acc[3] += alpha[k];
                }
            float d = (float)(fx * fy);
            uint8_t* o = out + ((size_t)y * ow + x) * 4;
            if (fit) {
                /* (the games: light = P + (1 - a) x what is behind. The console mixes the finished numbers: its colour and alpha
                 * are those that give the same picture over the usual background, and let as much of a brighter or a darker one
                 * through. A glow over a bright thing: the brighter it is, the more it hides) */
                float a = how == 1 ? 0 : acc[3] / d / 255.0f, r[3], b[3], k = 0, need = 0; const float wl[3] = { .3f, .59f, .11f };
                for (int q = 0; q < 3; q++) {
                    float P = acc[q] / d, B = behind[q], lo = B * .4f, hi = B < .1f ? .5f : fminf(1, B * 2.5f);   /* (over a dark thing, what is bright on it counts: Malamar's spots) */
                    r[q] = to_srgb(P + (1 - a) * B) / 255; b[q] = to_srgb(B) / 255;
                    k += wl[q] * (to_srgb(P + (1 - a) * hi) - to_srgb(P + (1 - a) * lo)) / fmaxf(1, to_srgb(hi) - to_srgb(lo));
                    float n1 = b[q] < .999f ? (r[q] - b[q]) / (1 - b[q]) : 0, n2 = b[q] > .001f ? 1 - r[q] / b[q] : 0;
                    need = fmaxf(need, fmaxf(n1, n2));
                }
                a = how == 1 ? 0 : 1 - (k < 0 ? 0 : k > 1 ? 1 : k);
                if (how == 3) {   /* (drawn solid, as it looks over the thing it always lies before: Cosmoem's nebula over the dark) */
                    for (int q = 0; q < 3; q++) o[q] = (uint8_t)((r[q] < 0 ? 0 : r[q] > 1 ? 1 : r[q]) * 255 + 0.5f);
                    o[3] = 255; continue;
                }
                if (!how) {   /* (the console keeps 8 steps of alpha: the colour then makes up for the rest) */
                    a = roundf(a * 7) / 7;
                    if (a < need - 0.01f) a = ceilf(fminf(1, need) * 7) / 7;
                }
                for (int q = 0; q < 3; q++) {
                    float v = r[q] - (1 - a) * b[q];
                    if (!how) v = a > 1e-3f ? v / a : r[q];
                    o[q] = (uint8_t)((v < 0 ? 0 : v > 1 ? 1 : v) * 255 + 0.5f);
                }
                o[3] = how == 1 ? 255 : (uint8_t)(a * 255 + 0.5f);
                continue;
            }
            for (int q = 0; q < 3; q++) o[q] = (uint8_t)(to_srgb(acc[q] / d) + 0.5f);
            o[3] = (uint8_t)(acc[3] / d + 0.5f);
        }
    FILE* g = fopen(argv[2], "wb");
    fwrite(&ow, 4, 1, g); fwrite(&oh, 4, 1, g); fwrite(out, 1, (size_t)ow * oh * 4, g);
    fclose(g);
    printf("%.4f %.4f %.4f\n", (double)covered / N, avg, all_ > 0 ? gl / all_ : 0.0);
    return 0;
}
