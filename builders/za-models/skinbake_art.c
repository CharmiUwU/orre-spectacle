/* skinbake IN OUT: one material's finished skin, baked in UV space.
 *
 * IN (little endian):
 *   u32 magic 'SKB1', u32 out_w, out_h, work_w, work_h, flags
 *     flags: 1 shade by the normal map and the mesh normals, 2 AO, 4 emission, 8 flip the normal map's green,
 *            16 layers: mask channel k paints layer k (else the albedo alone), 32 debug: write the shade only,
 *            128 the normal map's own UV transform (4 floats after the shadows),
 *            64 toon (Z-A's IkCharacter): lit texels take the layers' colours, shaded ones their shadowing colours
 *            2048 (forms2-art copy) crystal facets: rainbow texture + amount + gain after the triangles
 *            1024 (forms2-art copy) layer glows mix in order like the layer colours, instead of adding up
 *            512 eyes: where the layers cover at least half a texel, the albedo's leftover share is taken out
 *            256 metal reflection (flag 64 only): f32 metal[4] (each layer's MetallicLayerN, 0 none) after the normal
 *                map's UV transform; a metal layer's texels are shaded by what they reflect (see env_of)
 *   f32 key[3] (model space, normalised here), key_strength, fill_strength, ambient, detail, form, ao_strength
 *   f32 uv[4]: scale u, scale v, offset u, offset v (the material's UVScaleOffset); u32 wrap s, t (0 repeat, 1 clamp,
 *       2 mirror: where a texel of the mesh lands in the texture)
 *   f32 layer[4][4]: rgb linear, a: 1 used / 0 not
 *   f32 emis[5][4]: rgb linear, intensity; [0] the material's own (EmissionColor x EmissionIntensity, with the emission
 *       map or the albedo), [1..4] per layer (the layer's mask)
 *   f32 shadow[5][4] (flag 64 only): rgb linear, a used; [0] the material's ShadowingColor, [1..4] each layer's
 *   5 textures: albedo, mask, normal, ao, emission map: each u32 w, h, then w*h*4 bytes (w = 0: none)
 *   u32 ntri, then ntri * 3 vertices of f32 u, v, nx, ny, nz, tx, ty, tz, tw
 * OUT: u32 w, h, then w*h*4 bytes RGBA, sRGB, rows top down; and the coverage (texels any triangle covers), as a
 * fraction, on stdout.
 * Build: cc -O2 -o skinbake skinbake.c -lm */
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { uint32_t w, h; uint8_t* px; } Tex;
static float lin[256];

static float to_srgb(float x)
{
    if (x <= 0) return 0;
    if (x >= 1) return 255;
    return 255.0f * (x <= 0.0031308f ? x * 12.92f : 1.055f * powf(x, 1 / 2.4f) - 0.055f);
}

/* bilinear, wrapping; c: channel; as 0..1 (raw, not linearised) */
static float sample(const Tex* t, float u, float v, int c)
{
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

static void rd(void* p, size_t n, FILE* f) { if (fread(p, 1, n, f) != n) { fprintf(stderr, "skinbake: input cut short\n"); exit(1); } }
static void read_tex(Tex* t, FILE* f)
{
    rd(&t->w, 4, f); rd(&t->h, 4, f);
    t->px = NULL;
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

/* (flag 256: Z-A draws its metal layers (Mega Skarmory's gold, Mega Aggron's steel) mostly by their reflection probe,
 * which XD's light has nothing of: there a gold multiplied by the light stays one saturated yellow, where Z-A's runs
 * from its dark shadowing colour to pale highlights. The reflection of a studio around it - bright above, a dark band
 * at the horizon, a dim floor - as the battle camera sees it (from the front, 20 degrees up), by the surface's own
 * smooth normal. It depends on the normal's y and z only, so a body's mirrored halves, which share texels, agree.
 * 0: the shadowing colour, 1: the lit colour, above 1 a highlight) */
/* (skins3h, 2026-12-11: the first levels, 0.15 at the horizon and 0.45 the floor, left Skarmory's gold dark and olive) */
static float ENV_HORIZON = 0.3f, ENV_FLOOR = 0.6f;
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

int main(int argc, char** argv)
{
    if (argc < 3) { fprintf(stderr, "usage: skinbake IN OUT\n"); return 2; }
    for (int i = 0; i < 256; i++) { float c = i / 255.0f; lin[i] = c <= 0.04045f ? c / 12.92f : powf((c + 0.055f) / 1.055f, 2.4f); }
    FILE* f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    uint32_t magic, ow, oh, W, H, flags;
    rd(&magic, 4, f); rd(&ow, 4, f); rd(&oh, 4, f); rd(&W, 4, f); rd(&H, 4, f); rd(&flags, 4, f);
    float key[3], ks, fs, amb, detail, form, aos, uvt[4], layer[4][4], emis[5][4];
    rd(key, 12, f); rd(&ks, 4, f); rd(&fs, 4, f); rd(&amb, 4, f); rd(&detail, 4, f); rd(&form, 4, f); rd(&aos, 4, f);
    rd(uvt, 16, f); uint32_t wrap[2]; rd(wrap, 8, f); rd(layer, 64, f); rd(emis, 80, f);
    float shadow[5][4] = {{0}};
    if (flags & 64) rd(shadow, 80, f);
    /* (flag 128: the normal map has a UV transform of its own (Z-A's UVScaleOffsetNormal; its bodies' colour maps are
     * mirrored halves, UVScaleOffset 2,1, their normal maps not); it is sampled at the mesh's UV through it) */
    float nuvt[4] = { 0, 0, 0, 0 };
    if (flags & 128) rd(nuvt, 16, f);
    float metal[4] = { 0, 0, 0, 0 };
    if ((flags & 256) && (flags & 64)) rd(metal, 16, f); else flags &= ~256u;
    Tex alb, msk, nrm, ao, emt;
    read_tex(&alb, f); read_tex(&msk, f); read_tex(&nrm, f); read_tex(&ao, f); read_tex(&emt, f);
    uint32_t ntri; rd(&ntri, 4, f);
    float* tri = malloc((size_t)ntri * 27 * 4 + 4);
    rd(tri, (size_t)ntri * 27 * 4, f);
    /* (forms2-art, flag 2048: a crystal's facets as the battle camera sees them: after the triangles, a rainbow texture
     * and f32 amount, gain. Each texel's relief normal reflects the view; the reflection picks a colour of the
     * rainbow (as a sphere map), mixed into the colour by amount, times gain) */
    Tex rain; rain.px = NULL; float ir_amount = 0, ir_gain = 1;
    if (flags & 2048) { read_tex(&rain, f); rd(&ir_amount, 4, f); rd(&ir_gain, 4, f); }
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
    float* irsum = (rain.px) ? calloc(N * 3, sizeof(float)) : NULL;
    uint16_t* ircnt = (rain.px) ? calloc(N, sizeof(uint16_t)) : NULL;
    for (uint32_t t = 0; t < ntri; t++) {
        float* v[3] = { tri + t * 27, tri + t * 27 + 9, tri + t * 27 + 18 };
        float px[3], py[3];
        for (int k = 0; k < 3; k++) { px[k] = (v[k][0] * uvt[0] + uvt[2]) * W; py[k] = (v[k][1] * uvt[1] + uvt[3]) * H; }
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
                if (flags & 1) {
                    float nu = (xx + 0.5f) / W, nv = (yy + 0.5f) / H;
                    if (flags & 128) {
                        float mu = b0 * v[0][0] + b1 * v[1][0] + b2 * v[2][0], mv = b0 * v[0][1] + b1 * v[1][1] + b2 * v[2][1];
                        nu = mu * nuvt[0] + nuvt[2]; nv = mv * nuvt[1] + nuvt[3];
                    }
                    float l, sh = shade_of(g, g + 3, g[6], &nrm, nu, nv, flags, key, fill, amb, form, detail, ks, fs, &l);
                    size_t ii = (size_t)yy * W + xx;
                    shsum[ii] += sh; ltsum[ii] += l; if (cnt[ii] < 65535) cnt[ii]++;
                    if (envsum) envsum[ii] += env_of(g);
                    if (irsum) {
                        float Nn[3] = { v[0][2] + v[1][2] + v[2][2], v[0][3] + v[1][3] + v[2][3], v[0][4] + v[1][4] + v[2][4] }, T[3] = { g[3], g[4], g[5] }; norm3(Nn);   /* (the triangle's own facing: a cut crystal's facets) */
                        float dd = T[0] * Nn[0] + T[1] * Nn[1] + T[2] * Nn[2];
                        for (int q = 0; q < 3; q++) T[q] -= Nn[q] * dd;
                        norm3(T);
                        float B[3] = { (Nn[1] * T[2] - Nn[2] * T[1]) * g[6], (Nn[2] * T[0] - Nn[0] * T[2]) * g[6], (Nn[0] * T[1] - Nn[1] * T[0]) * g[6] };
                        float n[3] = { Nn[0], Nn[1], Nn[2] };
                        if (nrm.px) {
                            float tx = sample(&nrm, nu, nv, 0) * 2 - 1, ty = sample(&nrm, nu, nv, 1) * 2 - 1;
                            if (flags & 8) ty = -ty;
                            float tz = sqrtf(fmaxf(0, 1 - tx * tx - ty * ty));
                            for (int q = 0; q < 3; q++) n[q] = T[q] * tx + B[q] * ty + Nn[q] * tz;
                            norm3(n);
                        }
                        const float V[3] = { 0.0f, 0.342f, 0.940f };
                        float dv = n[0] * V[0] + n[1] * V[1] + n[2] * V[2];
                        float r[3] = { 2 * dv * n[0] - V[0], 2 * dv * n[1] - V[1], 2 * dv * n[2] - V[2] };
                        float ru = 0.5f + 0.5f * r[0], rv = 0.5f - 0.5f * r[1];
                        for (int q = 0; q < 3; q++) irsum[ii * 3 + q] += sample_lin(&rain, ru, rv, q);
                        if (ircnt[ii] < 65535) ircnt[ii]++;
                    }
                }
            }
    }
    size_t covered = 0;
    for (size_t i = 0; i < N; i++) covered += cov[i];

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
    for (uint32_t y = 0; y < H; y++)
        for (uint32_t x = 0; x < W; x++) {
            size_t i = (size_t)y * W + x;
            float u = (x + 0.5f) / W, v = (y + 0.5f) / H;
            float base[3] = { 1, 1, 1 }, c[3];
            alpha[i] = 255;
            if (alb.px) { for (int k = 0; k < 3; k++) base[k] = sample_lin(&alb, u, v, k); alpha[i] = (uint8_t)(sample(&alb, u, v, 3) * 255 + 0.5f); }
            memcpy(c, base, sizeof c);
            float cs[3];
            for (int q = 0; q < 3; q++) cs[q] = base[q] * (shadow[0][3] > 0 ? shadow[0][q] : 1.0f);
            float m[4] = { 0, 0, 0, 0 };
            if ((flags & 16) && msk.px)
                for (int k = 0; k < 4; k++) {
                    m[k] = sample(&msk, u, v, k);
                    if (layer[k][3] > 0 && m[k] > 0)
                        for (int q = 0; q < 3; q++) c[q] += (layer[k][q] * base[q] - c[q]) * m[k];
                    if ((flags & 64) && layer[k][3] > 0 && m[k] > 0) {
                        const float* sc = shadow[1 + k][3] > 0 ? shadow[1 + k] : layer[k];
                        for (int q = 0; q < 3; q++) cs[q] += (sc[q] * base[q] - cs[q]) * m[k];
                    }
                }
            if ((flags & 512) && (flags & 16) && msk.px) {
                /* (eyes: where two layers meet, the mask's anti-aliased edge leaves part of the plain albedo showing
                 * (the sequential mix keeps prod(1 - m) of it); magnified, that is a white ring between the pupil and
                 * the iris (Dachsbun's hollow eyes, Capsakid's rings). Where the layers cover at least half, the
                 * albedo's share is taken out and the layers fill the texel) */
                float P = 1;
                for (int k = 0; k < 4; k++) if (layer[k][3] > 0) P *= 1 - m[k];
                if (P > 1e-4f && P <= 0.5f)
                    for (int q = 0; q < 3; q++) c[q] = (c[q] - P * base[q]) / (1 - P);
            }
            if (flags & 64) memcpy(shc + i * 3, cs, sizeof cs);
            if (mw) {
                float tw = 0, tc[3] = { 0, 0, 0 };
                for (int k = 0; k < 4; k++) if (layer[k][3] > 0) {
                    mw[i] += metal[k] * m[k];
                    float w = metal[k] * m[k];
                    if (w <= 0) continue;
                    const float* sc = shadow[1 + k][3] > 0 ? shadow[1 + k] : layer[k];
                    float mx = fmaxf(sc[0], fmaxf(sc[1], sc[2]));
                    for (int q = 0; q < 3; q++) tc[q] += w * (mx > 1e-4f ? sc[q] / mx : 1.0f);
                    tw += w;
                }
                for (int q = 0; q < 3; q++) tint[i * 3 + q] = tw > 0 ? tc[q] / tw : 1.0f;
            }
            if ((flags & 2) && ao.px) {
                float a = sample(&ao, u, v, 0);
                for (int q = 0; q < 3; q++) c[q] *= 1 - aos + aos * a;
            }
            if (irsum && ircnt[i])
                for (int q = 0; q < 3; q++) c[q] += (irsum[i * 3 + q] / ircnt[i] * ir_gain - c[q]) * ir_amount;
            memcpy(col + i * 3, c, sizeof c);
            if (flags & 4) {
                float e0 = emis[0][3];
                if (e0 > 0) {
                    const Tex* src = emt.px ? &emt : alb.px ? &alb : NULL;
                    for (int q = 0; q < 3; q++) glow[i * 3 + q] += e0 * emis[0][q] * (src ? sample_lin(src, u, v, q) : 1);
                }
                for (int k = 0; k < 4; k++)
                    if ((flags & 1024) && layer[k][3] > 0 && m[k] > 0)   /* (forms2-art: a layer's glow covers the glow under it, as its colour does) */
                        for (int q = 0; q < 3; q++) glow[i * 3 + q] += (emis[1 + k][3] * emis[1 + k][q] - glow[i * 3 + q]) * m[k];
                    else if (!(flags & 1024) && emis[1 + k][3] > 0 && m[k] > 0)
                        for (int q = 0; q < 3; q++) glow[i * 3 + q] += emis[1 + k][3] * emis[1 + k][q] * m[k];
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
                            mc += (1.0f - mc) * hi;   /* (the highlight: towards white) */
                            cc += (mc - cc) * w;
                        }
                        float v = (flags & 32) ? s * 0.5f : cc * s + glow[k * 3 + q];
                        acc[q] += v;
                    }
                    acc[3] += alpha[k];
                }
            float d = (float)(fx * fy);
            uint8_t* o = out + ((size_t)y * ow + x) * 4;
            for (int q = 0; q < 3; q++) o[q] = (uint8_t)(to_srgb(acc[q] / d) + 0.5f);
            o[3] = (uint8_t)(acc[3] / d + 0.5f);
        }
    FILE* g = fopen(argv[2], "wb");
    fwrite(&ow, 4, 1, g); fwrite(&oh, 4, 1, g); fwrite(out, 1, (size_t)ow * oh * 4, g);
    fclose(g);
    printf("%.4f %.4f\n", (double)covered / N, avg);
    return 0;
}
