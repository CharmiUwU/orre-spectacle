"""Exercise the real startup guard in an empty temporary HOME. No game process."""
from pathlib import Path
import subprocess
import tempfile
import unittest


class Card(unittest.TestCase):
    def setUp(self):
        temp=tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root=Path(temp.name).resolve()
        self.card=self.root/'.orre-spectacle-11g'
        self.exe=self.root/'guard'
        (self.root/'orre11_paths.h').write_text(
            'static const char *const orre11_settings[][2] = {{"COLO_COOP","0"}};\n')
        (self.root/'test.c').write_text(r'''
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "battle.inc"
int main(void) {
    if (!orre11_start()) return 10;
    if (!getenv("XDG_DATA_HOME") || strcmp(getenv("XDG_DATA_HOME"),getenv("EXPECTED"))) return 20;
    if (getenv("COLO_STORY_EDITS") || getenv("COLO_STORY_TEAMS") || getenv("COLO_RANDOMIZER") ||
        getenv("COLO_LINK") || getenv("COLO_INPUT_ONLY") || getenv("COLO_NOCARD")) return 21;
    return strcmp(getenv("COLO_COOP"), "0");
}
''')
        subprocess.run(['clang','-std=gnu11','-Wall','-Werror','-I',self.root,'-I',
                        Path(__file__).resolve().parents[1]/'engine',self.root/'test.c','-o',self.exe],check=True)

    def guard(self,**env):
        data=dict(HOME=str(self.root),EXPECTED=str(self.card),COLO_STORY_EDITS='yes',COLO_STORY_TEAMS='yes',
                  COLO_LINK='yes',COLO_INPUT_ONLY='1',COLO_COOP='1',COLO_RANDOMIZER='1')
        return subprocess.run([self.exe],env={**data,**env},capture_output=True,timeout=5).returncode

    def test_story_boot(self):
        self.assertEqual(self.guard(),0)
        self.assertEqual(self.card.stat().st_mode&0o777,0o700)
        (self.card/'already-here').write_text('preserve')
        self.assertEqual(self.guard(),0)
        self.assertEqual((self.card/'already-here').read_text(),'preserve')

    def test_offline(self):
        for key in ('COLO_ONLINE','COLO_MULTIPLAYER','XD_HARNESS_PORT'):
            self.assertEqual(self.guard(**{key:'1'}),10)
        self.assertFalse(self.card.exists())

    def test_unsafe_home(self):
        self.assertEqual(self.guard(HOME='relative'),10)
        self.assertEqual(self.guard(HOME='/'+'x'*400),10)
        self.card.symlink_to(self.root)
        self.assertEqual(self.guard(),10)


if __name__=='__main__':
    unittest.main()
