"""Exercise the oversize Colosseum model fallback with synthetic registry entries."""
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


ENGINE = Path(__file__).resolve().parents[1] / 'story-engine'
CC = shutil.which('cc')


@unittest.skipUnless(CC, 'requires a C compiler')
class ModelSpaceTests(unittest.TestCase):
    def test_capacity_and_reuse(self):
        patch = (ENGINE / 'story-model-space.patch').read_text()
        helper = patch.split('@@', 2)[2].split('@@', 1)[0]
        body = '\n'.join(line[1:] for line in helper.splitlines() if line.startswith('+'))
        with TemporaryDirectory() as folder:
            exe = Path(folder) / 'check'
            subprocess.run([CC, '-std=c11', '-I', ENGINE, '-x', 'c', '-', '-o', exe],
                           input=FIXTURE.replace('MODEL_HELPER', body), text=True, check=True)
            subprocess.run([exe], check=True)


FIXTURE = r"""
#include <assert.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#undef memset
/* Pointer-sized in the fixture so the reserved pages can live in a normal
 * test buffer, without requiring a specific virtual memory address. */
typedef uintptr_t u32;
typedef int (*GSresReleaseFunc)(void);
typedef struct {
    u32 memHandle, group, id;
    void* data;
    GSresReleaseFunc release;
} GSresEntry;
static GSresEntry entries[4], *lbl_8047AC5C = entries;
static u32 lbl_8047AC60 = 4;
static struct { u32 handle[2]; } looks[] = {{{40, 41}}, {{42, 43}}};
static int nlooks = 2;
#define COLO_MEM_WINDOW_MIN (32u << 20)
static u32 colo_mem_window = COLO_MEM_WINDOW_MIN;
static unsigned char* ram;
#define MEM1_BASE ((u32)ram - COLO_MEM_WINDOW_MIN)
#include "story-model-space.inc"
MODEL_HELPER

static int veto(void) { return 0; }
int main(void) {
    ram = malloc(32u << 20);
    assert(ram);
    const u32 n = 9191684;
    assert(!storyModelBuffer(entries, n, 32, 40, 1, NULL));
    colo_mem_window = 48u << 20;
    assert(!storyModelBuffer(entries, n, 32, 8, 1, NULL));
    assert(!storyModelBuffer(entries, n, 64, 40, 1, NULL));
    assert(!storyModelBuffer(entries, (16u << 20)+1, 32, 40, 1, NULL));
    assert(storyModelBuffer(entries, n, 32, 40, 1, veto) == ram);
    assert(!entries[0].memHandle && entries[0].release == veto);
    ram[n-1] = 123;
    assert(!storyModelBuffer(entries+1, n, 32, 41, 2, NULL));
    colo_mem_window = 64u << 20;
    assert(storyModelBuffer(entries+1, n, 32, 41, 2, NULL) == ram+(16u << 20));
    assert(!storyModelBuffer(entries+2, n, 32, 42, 3, NULL));
    assert(ram[n-1] == 123);
    entries[0].data = NULL;
    assert(storyModelBuffer(entries+2, n, 32, 42, 3, NULL) == ram);
    assert(ram[n-1] == 0);
    free(ram);
}
"""
