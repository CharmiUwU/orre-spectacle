/* seen.c: which triangle is seen in each pixel, by a depth buffer. */
#include <math.h>

/* points: x and y in pixels, y running down, and z, larger is nearer; triangles: three points each; seen: a triangle's number or -1 */
void look(int count, const int *triangles, const double *points, int width, int height, float *depth, int *seen)
{
    for (int i = 0; i < width * height; i++) {
        depth[i] = -1e9f;
        seen[i] = -1;
    }
    for (int i = 0; i < count; i++) {
        const double *a = points + 3 * triangles[3 * i], *b = points + 3 * triangles[3 * i + 1], *c = points + 3 * triangles[3 * i + 2];
        const double area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1]);
        if (fabs(area) < 1e-12) continue;
        int x0 = (int)floor(fmin(a[0], fmin(b[0], c[0]))), x1 = (int)ceil(fmax(a[0], fmax(b[0], c[0])));
        int y0 = (int)floor(fmin(a[1], fmin(b[1], c[1]))), y1 = (int)ceil(fmax(a[1], fmax(b[1], c[1])));
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > width - 1) x1 = width - 1;
        if (y1 > height - 1) y1 = height - 1;
        for (int y = y0; y <= y1; y++)
            for (int x = x0; x <= x1; x++) {
                const double X = x + .5, Y = y + .5;
                const double f = ((b[0] - X) * (c[1] - Y) - (c[0] - X) * (b[1] - Y)) / area;
                const double g = ((c[0] - X) * (a[1] - Y) - (a[0] - X) * (c[1] - Y)) / area, k = 1 - f - g;
                if (f < -1e-7 || g < -1e-7 || k < -1e-7) continue;
                const float z = (float)(f * a[2] + g * b[2] + k * c[2]);
                const int o = y * width + x;
                if (z <= depth[o]) continue;
                depth[o] = z;
                seen[o] = i;
            }
    }
}
