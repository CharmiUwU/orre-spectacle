/* texdec6 W H BLOCKHEIGHTLOG2 IN OUT: a Switch (Tegra X1) block-linear BC6H (unsigned) texture's first mip to
 * W*H*3 little-endian float32 (RGB, linear, top row first). The block addressing is texdec.c's;
 * bcdec by iOrange (MIT) decodes the blocks. Built by: cc -O2 -o texdec6 texdec6.c */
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
    if (argc < 6) { fprintf(stderr, "usage: texdec6 W H BHLOG2 IN OUT\n"); return 2; }
    int w = atoi(argv[1]), h = atoi(argv[2]), bhl = atoi(argv[3]);
    FILE* in = fopen(argv[4], "rb"); if (!in) return 1;
    fseek(in, 0, SEEK_END); long n = ftell(in); fseek(in, 0, SEEK_SET);
    unsigned char* src = malloc(n); fread(src, 1, n, in); fclose(in);
    int bx = (w + 3) / 4, by = (h + 3) / 4;
    size_t row_bytes = (size_t)bx * 16, wg = (row_bytes + 63) / 64;
    size_t bh = (size_t)1 << bhl;
    while (bh > 1 && (size_t)by <= 8 * bh / 2) bh >>= 1;
    size_t pitch = (size_t)bx * 4 * 3;
    float* out = calloc((size_t)by * 4 * pitch, sizeof(float));
    unsigned char block[16];
    for (int y = 0; y < by; y++) for (int x = 0; x < bx; x++) {
        for (int k = 0; k < 16; k++) {
            size_t a = gob_addr((size_t)x * 16 + k, y, wg, bh);
            block[k] = a < (size_t)n ? src[a] : 0;
        }
        bcdec_bc6h_float(block, out + (size_t)y * 4 * pitch + (size_t)x * 12, (int)pitch, 0);
    }
    FILE* o = fopen(argv[5], "wb");
    for (int y = 0; y < h; y++) fwrite(out + (size_t)y * pitch, sizeof(float), (size_t)w * 3, o);
    fclose(o);
    return 0;
}
