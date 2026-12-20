"""Fast local checks. No ROMs, account, application or network required."""
import argparse
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import sys
import unittest
from unittest.mock import patch

sys.path.insert(0,str(Path(__file__).resolve().parents[1]))
import spectacle as app
from tools import common
from engine import exhibitions


class Tests(unittest.TestCase):
    def setUp(self):
        t=TemporaryDirectory()
        self.addCleanup(t.cleanup)
        self.dir=Path(t.name).resolve()
        self.config=self.dir/'config.json'
        self.args=argparse.Namespace(cmd='extract',packs='09',inputs=self.config,
                                     work=self.dir/'work',out=self.dir/'out')
        self.config.write_text('{}')

    def run_job(self):
        with redirect_stdout(io.StringIO()):
            app.run(self.args)

    def test_install_plan(self):
        self.assertEqual(app.resolve('04,03,3,00'),list(app.MODULES[:5]))
        self.assertEqual(app.resolve('09',True),['items'])
        self.assertEqual(app.resolve('07,08'),['engine','roster','mega','bond'])
        self.assertEqual(app.resolve('all'),list(app.MODULES))
        self.assertEqual(app.resolve('hd'),list(app.HD))
        for bad in ('','10','-2','03,,04'):
            with self.assertRaises(ValueError):app.resolve(bad)
        with self.assertRaises(ValueError):app.resolve('00',True)

    def test_missing(self):
        with self.assertRaisesRegex(ValueError,'usum'):self.run_job()
        self.assertFalse(self.args.work.exists())
        self.assertFalse(self.args.out.exists())

    def test_bad_images(self):
        bad=self.dir/'bad.3ds'
        self.config.write_text(json.dumps({'usum':bad.name}))
        bad.write_bytes(b'not a game')
        with self.assertRaisesRegex(ValueError,'Ultra Sun'):self.run_job()
        for key in ['xd','colo','usum','pbr','sword','za','arceus','scarlet']:
            with self.assertRaises(ValueError):app.check_input(key,bad)
        header=bytearray(0x400)
        header[0x100:0x104]=b'NCSD'
        header[0x120]=1
        header[0x300:0x304]=b'NCCH'
        header[0x350:0x35A]=b'CTR-P-A2BA'
        bad.write_bytes(header)
        with self.assertRaisesRegex(ValueError,'Wrong 3DS game'):self.run_job()
        header[0x350:0x35A]=b'CTR-P-A2AA'
        bad.write_bytes(header)
        with self.assertRaisesRegex(ValueError,'already be decrypted'):self.run_job()
        self.assertFalse(self.args.out.exists())

    def test_never_replace(self):
        self.args.out.mkdir()
        keep=self.args.out/'keep'
        keep.write_text('leave this alone')
        with self.assertRaisesRegex(ValueError,'never overwritten'):self.run_job()
        self.assertEqual(keep.read_text(),'leave this alone')
        self.args.out=self.dir/'dangling'
        self.args.out.symlink_to(self.dir/'missing')
        with self.assertRaisesRegex(ValueError,'never overwritten'):self.run_job()
        self.args.out=self.args.work/'oops'
        with self.assertRaisesRegex(ValueError,'separate'):self.run_job()

    def test_interrupted_stage(self):
        song=self.dir/'track.mp3'
        song.write_bytes(b'x')
        self.config.write_text(json.dumps({'theme':song.name}))
        self.args.packs='theme'
        def fail(k,ctx,paths,digests=None):
            self.assertEqual(k,'theme')
            (Path(ctx['out'])/'partial').write_text('incomplete')
            raise KeyboardInterrupt()
        with patch.object(app,'build_data',fail), self.assertRaises(KeyboardInterrupt):
            self.run_job()
        self.assertFalse(self.args.out.exists())
        self.assertFalse(list(self.dir.glob('.spectacle-*')))
        self.assertEqual(song.read_bytes(),b'x')

    def test_checksums(self):
        t=self.dir/'files'
        t.mkdir()
        with self.assertRaises(ValueError):common.seal(t)
        a=t/'example'
        a.write_text('test')
        common.seal(t)
        self.assertEqual(common.verify(t),1)
        a.write_text('bad')
        with self.assertRaisesRegex(ValueError,'mismatch'):common.verify(t)
        a.unlink()
        with self.assertRaises(ValueError):common.verify(t)
        a.write_text('test')
        (t/'extra').touch()
        with self.assertRaises(ValueError):common.verify(t)
        (t/'extra').unlink()
        (t/'linked').symlink_to(a)
        with self.assertRaisesRegex(ValueError,'Linked file'):common.verify(t)

    def test_tampered_cache(self):
        song=self.dir/'song.mp3'
        song.write_bytes(b'bad')
        self.config.write_text(json.dumps({'theme':song.name}))
        self.args.packs='theme'
        key=app.cache_key('theme',{'theme':song})
        cache=self.args.work/'cache/theme'/key
        cache.mkdir(parents=True)
        file=cache/'ash-theme.bin'
        file.write_text('ok')
        common.seal(cache)
        file.write_text('changed')
        with self.assertRaisesRegex(ValueError,'mismatch'):self.run_job()
        self.assertFalse(self.args.out.exists())
        song.write_bytes(b'other')
        self.assertNotEqual(app.cache_key('theme',{'theme':song}),key)

    def test_folder_digest(self):
        rom=self.dir/'romfs'
        folder=rom/'bin'
        folder.mkdir(parents=True)
        for n in range(257):
            (folder/f'{n:03}').write_bytes(b'abc')
        digest=app.input_digest(rom)
        self.assertIsNotNone(digest)
        last=folder/'256'
        last.write_bytes(b'abd')
        self.assertNotEqual(app.input_digest(rom),digest)
        last.write_bytes(b'abc')
        self.assertEqual(app.input_digest(rom),digest)
        last.rename(folder/'257')
        self.assertNotEqual(app.input_digest(rom),digest)
        last.symlink_to(folder/'257')
        self.assertIsNone(app.input_digest(rom))

    def test_cached_max_headers(self):
        from tools.engine import GENERATED
        paths={'sword':self.dir/'sword','colo':self.dir/'colo.iso'}
        paths['colo'].write_bytes(b'game')
        paths['sword'].mkdir()
        data=paths['sword']/'file'
        data.write_bytes(b'one')
        def convert(script,ctx):
            self.assertEqual(script.parent.name,'max-forms')
            folder=Path(ctx['mods'])/'max-forms'
            folder.mkdir()
            (folder/'xd_prop_data.inc').write_bytes(data.read_bytes())
        def install(name):
            root=self.dir/name
            ctx=dict(mods=str(root/'mods'),generated=str(root/'headers'),work=str(self.args.work))
            for part,names in {'sword-data':['itempictures.h','max_pose_times.inc'],
                               'rooms':['gmm_rooms.inc'],'motion':['motion_tracks.inc']}.items():
                folder=root/'mods'/part
                folder.mkdir(parents=True)
                for header in names:(folder/header).write_text(header)
                common.seal(folder)
            app.generate_headers(ctx,paths,{})
            self.assertEqual({p.name for p in (root/'headers').iterdir()},set(GENERATED))
            self.assertEqual((root/'headers/xd_prop_data.inc').read_bytes(),data.read_bytes())
        with patch.object(app,'invoke',side_effect=convert) as invoke, redirect_stdout(io.StringIO()):
            install('first')
            install('repeat')
            self.assertEqual(invoke.call_count,1)
            data.write_bytes(b'two')
            install('changed')
            self.assertEqual(invoke.call_count,2)

    def test_no_theme(self):
        folder=self.dir/'bond'
        folder.mkdir()
        (folder/'ash-bond-1.bin').write_bytes(b'x')
        app.settings('bond',folder)
        self.assertNotIn('XD_ASH_THEME',json.loads((folder/'pack.json').read_text())['settings'])
        (folder/'ash-theme.bin').touch()
        app.settings('bond',folder)
        self.assertIn('XD_ASH_THEME',json.loads((folder/'pack.json').read_text())['settings'])

    def test_exhibitions(self):
        deck=json.loads((common.ROOT/'engine/exhibitions.json').read_text())
        self.assertEqual(len({v['id'] for v in deck['arenas']}),97)
        self.assertEqual(len(deck['shows']),59)
        for enabled,count,venues in [(['roster'],1,44),(['roster','effects','z'],30,44),(app.MODULES,59,97)]:
            result=exhibitions.render(deck,enabled)
            self.assertEqual(result.count('static const OrreAction'),count)
            self.assertEqual(result.split('orre11_arenas[] = {')[1].count('    {'),venues)


    def test_featured_effects_in_playback(self):
        from tests.check_battle import check_playback
        shows=[{'title':'Normal','keys':['move-40913']},
               {'title':'Z','keys':['z-698-attack']},
               {'title':'Max','keys':['max-guard']}]
        log=('Spectacle: Z in Park\nZFX: 698 buildup starts at retrace 100\n'
             'ZFX: 698 attack starts at retrace 700\n(1): battle_end\n'
             'Spectacle: Max in Park\ngen8: dynamax fx: move max-guard starts at retrace 1200\n'
             '(2): battle_end\nSpectacle: Normal in Park\n'
             'moves fx: move move-40913 starts at retrace 1300\n(3): battle_end')
        check_playback(log,shows,1,3)
        with self.assertRaisesRegex(ValueError,'z-698-attack'):
            check_playback(log.replace('698 attack','698 buildup'),shows,1,3)
        with self.assertRaisesRegex(ValueError,'max-guard'):
            check_playback(log.replace('max-guard','max-water')+
                           '\ngen8: dynamax fx: move max-guard starts at retrace 1500',shows,1,3)

    def test_eight_stock_groups(self):
        packs=app.resolve('stock-full')
        self.assertEqual(packs,list(app.STOCK + app.LATER))
        self.assertEqual(len(packs),8)
        self.assertEqual(app.missing_recipes(packs),[])
        self.assertEqual(set(app.INPUTS['stock-za']),{'colo','za','za-base'})
        self.assertEqual(set(app.INPUTS['stock-max']),{'colo','sword'})
        self.assertNotIn('za-base',app.INPUTS['stock-variants'])

    def test_standalone_move_audio(self):
        packs=app.resolve('move-audio',True)
        self.assertEqual(packs,['move-audio'])
        self.assertEqual(app.missing_recipes(packs),[])
        self.assertEqual(set(app.INPUTS['move-audio']),{'sword','usum','scarlet','za'})
        self.assertFalse(app.missing_recipes(app.resolve('all,move-audio')))

    def test_independent_z_bank(self):
        packs=app.resolve('03,04')
        self.assertEqual(packs,list(app.MODULES[:5]))
        self.assertEqual(app.missing_recipes(packs),[])
        for selection in ('02','05','06','04,05','04,06','all'):
            self.assertFalse(app.missing_recipes(app.resolve(selection)))
            self.assertTrue(app.full_effects(app.resolve(selection)))
        self.assertFalse(app.full_effects(packs))
        self.assertEqual(app.required_inputs(['effects','z']),['pbr','usum','xd'])
        self.assertEqual(app.required_inputs(['effects']),['scarlet','scarlet-base','sword','usum','za'])
        for file in ['z-audio.bin','zfx-ordinary-4.bin']:
            (self.dir/file).touch()
        app.settings('effects',self.dir)
        values=json.loads((self.dir/'pack.json').read_text())['settings']
        self.assertEqual(values['COLO_DYNAMAX_FX'],'@/z-audio.bin')
        self.assertNotIn('COLO_DYNAMAX_PTCL',values)

    def test_stadium_profiles_from_source(self):
        from release.game_archive import check_venue_profiles
        self.assertEqual(check_venue_profiles(),(53,55))

    def test_independent_stadium_build(self):
        selection=app.resolve('03,07,08,09')
        self.assertEqual(selection,['engine','roster','stadiums','mega','bond','items'])
        self.assertFalse(app.missing_recipes(selection))
        self.assertEqual(app.resolve('previews',True),['previews'])
        self.assertTrue({'scarlet-base','sword-base','za-base','arceus'}<=set(app.INPUTS['roster']))

    def test_catalog_subset(self):
        from tools.catalog import create
        folder=self.dir/'catalog'
        folder.mkdir()
        create(folder,{'roster','mega','bond'})
        deck=json.loads((folder/'Exhibitions.json').read_text())
        self.assertEqual(len(deck['arenas']),44)
        self.assertTrue(all(s['pack'] in {'roster','mega','bond'} for s in deck['shows']))
        self.assertNotIn('%%',(folder/'Catalog/index.html').read_text())

    def test_invalid_config(self):
        for cfg in [{'key_file':'test'}, [], {'usum':True}]:
            self.config.write_text(json.dumps(cfg))
            with self.assertRaises(ValueError):app.read_config(self.config)

    def test_dirty_source(self):
        source=self.dir/'repo'
        source.mkdir()
        common.git(source,'init','-q')
        f=source/'ok'
        f.write_text('source')
        common.git(source,'add','ok')
        common.git(source,'-c','user.name=Test','-c','user.email=test@localhost',
                   '-c','commit.gpgsign=false','commit','-q','-m','initial')
        commit=common.git(source,'rev-parse','HEAD')
        with patch.dict(common.PINS,{'test':('unused',commit)}):
            clean=common.source('test',self.args.work,source)
            (clean/'ok').write_text('changed')
            with self.assertRaisesRegex(ValueError,'Changed test sources'):
                common.source('test',self.args.work,source)


if __name__=='__main__':
    unittest.main()
