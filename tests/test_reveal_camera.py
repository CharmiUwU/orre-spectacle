"""Exercise the shared reveal camera without a game disc or graphics device."""
from pathlib import Path
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


ENGINE = Path(__file__).resolve().parents[1] / 'story-engine'
CC = shutil.which('cc')


@unittest.skipUnless(CC, 'requires a C compiler')
class CameraTests(unittest.TestCase):
    def test_camera_tracks(self):
        # Run the actual adjustment on a stationary synthetic shot. This isolates
        # jumps due to this layer from the game's own intentional camera cuts.
        keys = re.findall(r'case (\d+) \* 256 \+ (\d+):',
                          (ENGINE / 'reveal_camera.inc').read_text())
        self.assertTrue(keys)
        self.assertEqual(len(keys), len(set(keys)))
        selections = ','.join(str(int(n)*256 + int(f)) for n, f in keys)
        with TemporaryDirectory() as folder:
            exe = Path(folder) / 'check'
            subprocess.run([CC, '-std=c99', '-I', ENGINE, '-x', 'c', '-', '-o', exe, '-lm'],
                           input=FIXTURE.replace('FORM_LIST', selections), text=True, check=True)
            subprocess.run([exe], check=True)


FIXTURE = r"""
#include <assert.h>
#include <math.h>
typedef int s32;
typedef float f32;
static s32 key;
static s32 colo_megafx_sil(s32 op, s32 a, s32 b) {
    assert(op == 4 && !a && !b);
    return key;
}
static f32 mfx_ramp(s32 f, s32 start, s32 end) {
    f32 u = (f32)(f - start) / (f32)(end - start);
    return u <= 0 ? 0 : u >= 1 ? 1 : u*u*(3 - 2*u);
}
int main(void) {
    const struct { int mark_from; } run = {279}, *r = &run;
    const int forms[] = {0, 658 * 256 + 1, FORM_LIST};
    for (unsigned j = 0; j < sizeof(forms) / sizeof(*forms); ++j) {
        key = forms[j];
        int changed = 0;
        f32 last[3] = {0, 0, 1};
        for (int f = 0; f <= 408; ++f) {
            int i;
            f32 a[3] = {0}, e[3] = {0, 0, 1};
            #include "reveal_camera.inc"
            for (i = 0; i < 3; ++i) {
                assert(isfinite(a[i]) && isfinite(e[i]));
                assert(fabsf(e[i] - last[i]) < 0.14f);
                last[i] = e[i];
            }
            assert(e[2] >= 1 && e[2] < 3 && e[1] == a[1]);
            if (e[0] || e[1] || e[2] != 1) changed = 1;
            if (f <= 182) assert(!changed);
            if (key == 302 * 256 + 1 && f == 310) assert(e[0] > 0.5f);
            if (key == 362 * 256 + 1 && f == 216) assert(e[1] == 0);
            if (key == 362 * 256 + 1 && f == 245) assert(e[1] > 0.15f);
        }
        assert(changed == (j >= 2));
    }
    return 0;
}
"""
