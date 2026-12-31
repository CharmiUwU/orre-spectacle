"""Exercise the shared G-Max camera without a disc, models or GPU."""
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


HOST = Path(__file__).resolve().parents[1] / 'engine' / 'src' / 'host'
CC = shutil.which('cc')


@unittest.skipUnless(CC, 'requires a C compiler')
class GMaxDirectionTests(unittest.TestCase):
    def test_director(self):
        with TemporaryDirectory() as folder:
            exe = Path(folder) / 'gmax'
            subprocess.run([CC, '-std=c11', '-I', str(HOST), '-x', 'c', '-',
                            '-o', str(exe), '-lm'], input=CHECK, text=True, check=True)
            subprocess.run([exe], cwd=folder, check=True)


CHECK = r"""
#include <assert.h>
#include <math.h>
#include <stdint.h>
#include <string.h>
typedef float f32;
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef int32_t s32;
#include "gen8_dmxfx_share.h"
enum { GMM_NS = 72, GMM_NB = 6 };
static const u8 gmm_room_bands[] = {3, 15, 30, 50, 80, 120, 200};
/* What the effect player hands to the director, all of it "as planned". */
static f32 gmm_wide[2], gmm_side, gmm_rock[2];
static int gmm_front;
static f32 dmh_ease(u32 e, f32 t) { (void)e; return t; }
static u32 fightFloor_GetFightFloorDataId(u32 floor) { return floor; }
static int g6_is_doubles(void) { return 0; }
static int colo_camera_17(void) { return 1; }
static const u16 *test_room;
static const u16 *gmm_room(void) { return test_room; }
static int dmh_off(const char *key) { (void)key; return 0; }
#include "gmm_director.inc"

static void check_shot(const GmmShot *shot, int side, float defender, const u16 *room)
{
    GmmTravel track = {0};
    track.accent = gmm_accent(shot->key);
    test_room = room;
    track.eevee = !strcmp(shot->key, "gmax-cuddle");
    const float forward[3] = {side, 0, 0};
    float previous[3] = {0}, lens = 0;
    for (int f = 0; f <= shot->release; f++) {
        int target = f >= shot->cut;
        float h = target ? defender : 100;
        float foot[3] = {(target ? 56 : -56) * side, 0, 42};
        /* Simulate extra cuts inside the source animation. Only the change
         * of subject is allowed to break the continuity of a held shot. */
        float shift = (f / 36) % 2 ? 1 : -1;
        float eye[3] = {side * 110, 80, 100 * shift};
        float at[3] = {foot[0], .5f*h, foot[2]};
        float fov = 50 + 17 * shift;
        gmm_direct(shot, &track, f, foot, forward, h, .5f*h, 1, 0, room, eye, at, &fov);
        assert(fov >= 25 && fov <= 98 && eye[1] >= 4);
        float v[3] = {at[0]-eye[0], at[1]-eye[1], at[2]-eye[2]};
        float d = hypotf(hypotf(v[0], v[2]), v[1]);
        assert(isfinite(d) && d > 1);
        float dot = 0;
        for (int i = 0; i < 3; i++) {
            dot += previous[i] * (v[i] / d);
            previous[i] = v[i] / d;
        }
        if (f && f != shot->cut) {
            assert(dot > .9848f); /* 10 degrees, including every Rapid Flow strike */
            assert(fabsf(fov - lens) <= 1.601f);
        }
        lens = fov;
    }
}

int main(void)
{
    _Static_assert(DX_W_ACCENT == 64 && DX_STAGE_WORDS == 80, "stage layout");
    assert(!gmm_accent("gmax-unknown"));
    u16 small[GMM_NS * GMM_NB];
    for (int i = 0; i < GMM_NS * GMM_NB; i++)
        small[i] = i % GMM_NB < 4 ? 115 : 68;
    int directed = 0, other = 0;
    for (size_t i = 0; i < sizeof gmm_shots / sizeof *gmm_shots; i++) {
        const GmmShot *shot = &gmm_shots[i];
        assert(gmm_plan(shot->key) == shot);
        const GmmAccent *a = gmm_accent(shot->key);
        if (strncmp(shot->key, "gmax-", 5)) {
            assert(!a);
            other++;
            continue;
        }
        directed++;
        assert(a && a->style >= GM_EMBER && a->style <= GM_VOID);
        assert(a->beat[0] >= shot->cut && a->core && a->edge);
        int last = 0;
        for (int b = 0; b < 4; b++) {
            if (!a->beat[b]) continue;
            assert((!b || a->beat[b-1]) && a->beat[b] > last && a->beat[b] < shot->release);
            last = a->beat[b];
        }
        for (int side = -1; side <= 1; side += 2) {
            check_shot(shot, side, 6, NULL);
            check_shot(shot, side, 14, small);
            check_shot(shot, side, 100, small);
        }
    }
    assert(directed == 33 && other == 19);
    assert(sizeof gmm_accents / sizeof *gmm_accents == directed);
}
"""


if __name__ == '__main__':
    unittest.main()
