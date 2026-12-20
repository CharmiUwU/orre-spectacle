/* texdec FORMAT WIDTH HEIGHT BLOCKHEIGHTLOG2 IN OUT [OUTW OUTH]: a Switch (Tegra X1) block-linear texture's first mip to RGBA8.
 * FORMAT: bc1 bc2 bc3 bc4 bc5 bc7 rgba8 r8 rg8 (bcdec by iOrange, MIT, does the blocks) */
#define BCDEC_IMPLEMENTATION
#include "bcdec.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static size_t gob_addr(size_t x, size_t y, size_t width_gobs, size_t bh)
{
    size_t a = (y / (8 * bh)) * 512 * bh * width_gobs + (x / 64) * 512 * bh + ((y % (8 * bh)) / 8) * 512;
    return a + ((x % 64) / 32) * 256 + ((y % 8) / 2) * 64 + ((x % 32) / 16) * 32 + (y % 2) * 16 + (x % 16);
}
int main(int argc, char** argv)
{
    if (argc < 7) { fprintf(stderr, "usage: texdec FORMAT W H BHLOG2 IN OUT\n"); return 2; }
    const char* f = argv[1]; int w = atoi(argv[2]), h = atoi(argv[3]), bhl = atoi(argv[4]);
    int bpb = 16, bw = 4;
    if (!strcmp(f, "bc1") || !strcmp(f, "bc4")) bpb = 8;
    if (!strcmp(f, "rgba8")) { bpb = 4; bw = 1; }
    if (!strcmp(f, "r8")) { bpb = 1; bw = 1; }
    if (!strcmp(f, "rg8")) { bpb = 2; bw = 1; }
    FILE* in = fopen(argv[5], "rb"); if (!in) return 1;
    fseek(in, 0, SEEK_END); long n = ftell(in); fseek(in, 0, SEEK_SET);
    unsigned char* src = malloc(n); fread(src, 1, n, in); fclose(in);
    int bx = (w + bw - 1) / bw, by = (h + bw - 1) / bw;
    size_t row_bytes = (size_t)bx * bpb, wg = (row_bytes + 63) / 64;
    /* (the block height shrinks for small textures, as the hardware's) */
    size_t bh = (size_t)1 << bhl;
    while (bh > 1 && (size_t)by <= 8 * bh / 2) bh >>= 1;
    unsigned char* out = calloc((size_t)bx * bw * by * bw, 4);
    size_t pitch = (size_t)bx * bw * 4;
    unsigned char block[16], tmp[4 * 4 * 4];
    for (int y = 0; y < by; y++) for (int x = 0; x < bx; x++) {
        for (int k = 0; k < bpb; k++) {
            size_t a = gob_addr((size_t)x * bpb + k, y, wg, bh);
            block[k] = a < (size_t)n ? src[a] : 0;
        }
        unsigned char* dst = out + (size_t)y * bw * pitch + (size_t)x * bw * 4;
        if (!strcmp(f, "rgba8")) { memcpy(dst, block, 4); continue; }
        if (!strcmp(f, "r8")) { dst[0] = dst[1] = dst[2] = block[0]; dst[3] = 255; continue; }
        if (!strcmp(f, "rg8")) { dst[0] = dst[1] = dst[2] = block[0]; dst[3] = block[1]; continue; }
        if (!strcmp(f, "bc1")) bcdec_bc1(block, dst, (int)pitch);
        else if (!strcmp(f, "bc2")) bcdec_bc2(block, dst, (int)pitch);
        else if (!strcmp(f, "bc3")) bcdec_bc3(block, dst, (int)pitch);
        else if (!strcmp(f, "bc7")) bcdec_bc7(block, dst, (int)pitch);
        else if (!strcmp(f, "bc4")) {
            bcdec_bc4(block, tmp, 4);
            for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { unsigned char v = tmp[r * 4 + c]; unsigned char* p = dst + r * pitch + c * 4; p[0] = p[1] = p[2] = v; p[3] = 255; }
        } else if (!strcmp(f, "bc5")) {
            bcdec_bc5(block, tmp, 8);
            for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) { unsigned char* p = dst + r * pitch + c * 4; p[0] = tmp[r * 8 + c * 2]; p[1] = tmp[r * 8 + c * 2 + 1]; p[2] = 255; p[3] = 255; }
        } else { fprintf(stderr, "format %s\n", f); return 3; }
    }
    FILE* o = fopen(argv[6], "wb");
    int ow = argc > 8 ? atoi(argv[7]) : w, oh = argc > 8 ? atoi(argv[8]) : h;
    if (ow == w && oh == h) for (int y = 0; y < h; y++) fwrite(out + (size_t)y * pitch, 1, (size_t)w * 4, o);
    else {   /* a box filter down to OUTW x OUTH (each a divisor of the size) */
        int fx = w / ow, fy = h / oh; unsigned char px[4];
        for (int y = 0; y < oh; y++) for (int x = 0; x < ow; x++) {
            unsigned s4[4] = {0, 0, 0, 0};
            for (int j = 0; j < fy; j++) for (int i = 0; i < fx; i++) { unsigned char* q = out + (size_t)(y * fy + j) * pitch + (size_t)(x * fx + i) * 4; for (int c = 0; c < 4; c++) s4[c] += q[c]; }
            for (int c = 0; c < 4; c++) px[c] = (unsigned char)((s4[c] + fx * fy / 2) / (fx * fy));
            fwrite(px, 1, 4, o);
        }
    }
    fclose(o);
    return 0;
}
