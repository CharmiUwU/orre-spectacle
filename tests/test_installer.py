"""Fast local checks. No ROMs, account, application or network required."""
import argparse
from contextlib import redirect_stdout
import io
import json
from pathlib import Path
import runpy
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
        self.assertEqual(app.resolve('10'),['engine','roster','trainers'])
        for bad in ('','11','-2','03,,04'):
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
        def fail(k,ctx,paths,digests=None,made=None):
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

    def test_headers(self):
        """The tables come from three stages and the arena measurements, and every name has one source."""
        from tools.engine import GENERATED
        class Made:
            def path(_,name):return self.dir/name
        others=sorted(set(GENERATED)-{'gmm_rooms.inc'})
        shares={name:others[i::3] for i,name in enumerate(app.HEADER_STAGES)}
        for name,tables in shares.items():
            (self.dir/name).mkdir()
            for table in tables:(self.dir/name/table).write_text(name)
            (self.dir/name/'places.json').write_text(json.dumps({t:GENERATED[t] for t in tables}))
        def rooms(key,ctx,paths,digests=None,made=None):
            self.assertEqual(key,'rooms')
            folder=Path(ctx['mods'])/'rooms'
            folder.mkdir(parents=True,exist_ok=True)
            (folder/'gmm_rooms.inc').write_text('rooms')
        with patch.object(app,'build_data',rooms):
            ctx=dict(mods=str(self.dir/'mods'),generated=str(self.dir/'headers'))
            app.generate_headers(ctx,{},{},Made())
            self.assertEqual({p.name for p in (self.dir/'headers').iterdir()},set(GENERATED))
            self.assertEqual((self.dir/'headers'/others[0]).read_text(),'move-tables')
            (self.dir/'move-programs/places.json').write_text(json.dumps({others[0]:GENERATED[others[0]]}))
            (self.dir/'move-programs'/others[0]).write_text('again')
            with self.assertRaisesRegex(ValueError,'Two recipes'):
                app.generate_headers({**ctx,'generated':str(self.dir/'other')},{},{},Made())

    def stage_folder(self,**rows):
        """a stand-in for tools.stages.Stages with these finished stages"""
        for name,names in rows.items():
            folder=self.dir/'stages'/name.replace('_','-')
            for file in names:
                (folder/file).parent.mkdir(parents=True,exist_ok=True)
                (folder/file).write_text(file)
        class Made:
            def path(_,name):return self.dir/'stages'/name
        return Made()

    def test_packs_from_stages(self):
        made=self.stage_folder(attack_join=['moves-fx.bin','moves-ptcl.bin','zfx-ordinary.bin','moves-table.bin'],
                               newest_small=['dynamax-cloud.bin'])
        base=self.dir/'stages/11g-max'
        (base/'max-assets').mkdir(parents=True)
        (base/'max-assets/camera.bin').write_text('camera')
        (base/'wideuse-2.bin').write_text('wide')
        ctx={'mods':str(self.dir/'mods')}
        for key in ('effects','ordinary','max'):
            app.build_data(key,ctx,{},{},made)
            folder=self.dir/'mods'/key
            self.assertGreater(common.verify(folder),1)
            pack=json.loads((folder/'pack.json').read_text())
            self.assertEqual(pack['version'],app.VERSION)
            self.assertEqual(pack['requires'],list(app.DEPS[key]))
        self.assertEqual((self.dir/'mods/max/max-assets/camera.bin').read_text(),'camera')
        (self.dir/'stages/attack-join/moves-fx.bin').unlink()
        with self.assertRaisesRegex(ValueError,'attack-join did not produce moves-fx.bin'):
            app.build_data('effects',{'mods':str(self.dir/'again')},{},{},made)

    def test_trainers(self):
        packs=app.resolve('all')
        with redirect_stdout(io.StringIO()) as said:
            self.assertEqual(app.without_optional(packs,'all',{'masters':self.dir}),packs)
            self.assertEqual(said.getvalue(),'')
            self.assertEqual(app.without_optional(packs,'all',{}),packs[:-1])
            self.assertIn('masters',said.getvalue())
            for named in ('10','all,trainers'):
                self.assertIn('trainers',app.without_optional(app.resolve(named),named,{}))
        self.assertIn('masters',app.required_inputs(['trainers']))
        with self.assertRaisesRegex(ValueError,'one folder with a .pmx file'):app.check_input('masters',self.dir)
        made=self.stage_folder(masters_models=['trainers/00_red/battle.pkx','hands.bin'],
                               masters_faces=['trainers/00_red/faces.bin'],masters_tracks=['mouths.bin'])
        app.build_data('trainers',{'mods':str(self.dir/'mods')},{},{},made)
        folder=self.dir/'mods/trainers'
        self.assertEqual({k for k,_ in common.files(folder/'masters')},{'00_red/battle.pkx','00_red/faces.bin','hands.bin','mouths.bin'})
        (folder/'Trainers.txt').write_text('left,right')      # (the player's own list may change at any time)
        self.assertEqual(common.verify(folder),5)

    def test_trainer_lists(self):
        """Both lists name trainers of the table. A player's own list is read like the game reads it, and a wrong name gets a hint."""
        from tools import stages
        lists=runpy.run_path(str(stages.TRAINERS.with_name('lists.py')))
        pairs=lists['pairs']
        self.assertEqual(len(pairs(stages.TRAINERS)),20)
        everybody=[name for pair in pairs(stages.TRAINERS.with_name('trainers-all.txt')) for name in pair if name]
        self.assertEqual(sorted(everybody),sorted(lists['TRAINERS']))
        own=self.dir/'own.txt'
        for word in ('','random\n','  random  # two of these in every battle\n'):      # (the word is no battle and no trainer)
            own.write_text('# mine\n'+word+'91_cynthia , 111_lance  # both\n\n,00_red_frlg\n')
            self.assertEqual(pairs(own),[('91_cynthia','111_lance'),('','00_red_frlg')])
        own.write_text('91_cyntia,\n')
        with self.assertRaisesRegex(ValueError,'line 1.*91_cynthia'):pairs(own)

    def test_every_setting_has_its_file(self):
        for key in app.MODULES[1:]:
            values=json.loads((common.ROOT/'modules'/f'{key}.json').read_text())
            self.assertEqual((values['id'],values['version']),(key,app.VERSION))
            if key in app.MADE:
                self.assertEqual({v[2:] for v in values['settings'].values() if v.startswith('@/')},{name.split('/')[0] for name in app.MADE[key]})

    def test_stages(self):
        from tools import stages
        order=stages.needed(stages.STAGES)
        self.assertEqual(set(order),set(stages.STAGES)|set(stages.FIRST))
        for name,(games,behind,shared) in stages.STAGES.items():
            self.assertTrue(set(games)<={'xd','colo','usum','pbr','masters',*stages.SWITCH})
            self.assertTrue(all(order.index(other)<order.index(name) for other in behind))
            self.assertTrue((common.ROOT/'builders'/name/'build.py').is_file(),name)
            for folder in shared:
                self.assertTrue(any((common.ROOT/'builders'/folder).glob('**/*.py')),folder)
        self.assertTrue({stage for pack in app.MADE for _,stage,_ in app.parts(pack)}<=set(order))
        with self.assertRaisesRegex(ValueError,'Unknown stage'):stages.needed(['nothing'])

    def test_finished_stage_is_reused(self):
        from tools import stages
        calls=[]
        def run(made,name,dest,ready):
            calls.append((name,sorted(ready)))
            (made.work/'parts'/name/'half done').mkdir(parents=True)
            dest.mkdir()
            (dest/'made').write_text(name)
        game=self.dir/'game'
        game.mkdir()
        (game/'file').write_text('one')
        rows={'first':(('sword',),(),()),'second':(('usum',),('first',),())}
        with patch.dict(stages.STAGES,rows,clear=True), patch.object(stages.Stages,'run',run), \
                patch.object(stages,'revision',lambda name:name), redirect_stdout(io.StringIO()):
            paths={'sword':game,'usum':game}
            made=stages.Stages(paths,self.args.work)
            folder=made.path('second')
            self.assertEqual(calls,[('first',[]),('second',['first'])])
            self.assertEqual(list((made.work/'parts').iterdir()),[])
            self.assertEqual(stages.Stages(paths,self.args.work).path('second'),folder)
            self.assertEqual(len(calls),2)
            (game/'file').write_text('two')
            self.assertNotEqual(stages.Stages(paths,self.args.work).path('second'),folder)
            self.assertEqual(len(calls),4)
            (folder/'made').write_text('broken')
            (game/'file').write_text('one')
            with self.assertRaisesRegex(ValueError,'mismatch'):stages.Stages(paths,self.args.work).path('second')
            with self.assertRaisesRegex(ValueError,'needs usum'):stages.Stages({'sword':game},self.args.work).path('second')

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

    def test_stages_side_by_side(self):
        from tools import stages
        import threading
        rows={'one':((),('11g-z',),()),'two':((),('one','11g-mega'),())}
        first={'11g-z':(('z',),()),'11g-mega':(('mega',),())}
        started,events=[],{name:threading.Event() for name in (*rows,*first)}
        def run(made,name,dest,ready):
            started.append(name)
            if name=='11g-mega':self.assertTrue(events['one'].wait(5),'the second lane has to run meanwhile')
            if name=='broken':raise ValueError('no such file')
            dest.mkdir()
            (dest/'made').write_text(name)
            events[name].set()
        with patch.dict(stages.STAGES,rows,clear=True), patch.dict(stages.FIRST,first,clear=True), \
                patch.dict(stages.PINS,{},clear=True), patch.object(stages.Stages,'run',run), \
                patch.object(stages,'revision',lambda name:name), patch.object(stages,'CONVERTERS',common.Converters()), \
                patch.object(stages.Stages,'model_tools',lambda made:started.append('tools')), redirect_stdout(io.StringIO()):
            made=stages.Stages({},self.args.work)
            made.prepare(['two'])
            self.assertEqual((started[0],started[-1]),('tools','two'))
            self.assertEqual(sorted(started),['11g-mega','11g-z','one','tools','two'])
            self.assertEqual((made.path('two')/'made').read_text(),'two')
            stages.STAGES.update(broken=((),('one',),()),after=((),('broken',),()))
            with self.assertRaisesRegex(ValueError,'no such file'):stages.Stages({},self.args.work).prepare(['after'])
            self.assertNotIn('after',started)

    def test_stopped_converter_leaves_nothing_running(self):
        import os, signal, threading, time
        script=self.dir/'build.py'
        script.write_text('''from concurrent.futures import ProcessPoolExecutor
import multiprocessing,os,sys,time
from pathlib import Path
import runpy
os.dup2(os.open(os.devnull,os.O_WRONLY),2)
def work(folder):
    Path(folder,str(os.getpid())).touch()
    time.sleep(60)
if __name__=='__main__':
    with ProcessPoolExecutor(2,mp_context=multiprocessing.get_context('spawn')) as pool:
        list(pool.map(work,sys.argv[1:]*6))
''')
        def wait(done):
            end=time.monotonic()+10
            while not done():
                self.assertLess(time.monotonic(),end)
                time.sleep(.02)
        def gone(pid):
            try:os.kill(pid,0)
            except ProcessLookupError:return True
        for how in ('stop','kill'):
            made,folder,errors=common.Converters(),self.dir/how,[]
            folder.mkdir()
            def run():
                try:made.run(script,folder)
                except subprocess.CalledProcessError as error:errors.append(error)
            lane=threading.Thread(target=run)
            lane.start()
            wait(lambda:len(list(folder.iterdir()))==2)
            leader=next(iter(made.running)).pid
            made.stop() if how=='stop' else os.kill(leader,signal.SIGKILL)
            lane.join(10)
            self.assertEqual((lane.is_alive(),len(errors),made.running),(False,1,set()))
            for pid in [leader,*(int(file.name) for file in folder.iterdir())]:wait(lambda:gone(pid))
        with self.assertRaisesRegex(ValueError,'stopped'):
            made.stop()
            made.run(script,folder)

    def test_second_ctrl_c_leaves_nothing_running(self):
        import os, signal, time
        script,program,folder=self.dir/'build.py',self.dir/'program.py',self.dir/'pids'
        folder.mkdir()
        script.write_text('''import os,signal,sys,time
from pathlib import Path
signal.signal(signal.SIGINT,signal.SIG_IGN)
Path(sys.argv[1],str(os.getpid())).touch()
time.sleep(60)
''')
        # A shell starts background jobs with Control-C switched off. The test must not depend on that.
        program.write_text(f'''import signal,subprocess,sys,threading,time
signal.signal(signal.SIGINT,signal.default_int_handler)
sys.path.insert(0,{str(app.ROOT)!r})
from tools.common import CONVERTERS
def lane():
    try:CONVERTERS.run({str(script)!r},{str(folder)!r})
    except subprocess.CalledProcessError:pass
lanes=[threading.Thread(target=lane,daemon=True) for _ in range(2)]
for one in lanes:one.start()
try:
    while True:time.sleep(.02)
except KeyboardInterrupt:CONVERTERS.stop()
''')
        def wait(done):
            end=time.monotonic()+20
            while not done():
                self.assertLess(time.monotonic(),end)
                time.sleep(.02)
        def gone(pid):
            try:os.kill(pid,0)
            except ProcessLookupError:return True
        process=subprocess.Popen([sys.executable,'-I','-B',str(program)],stderr=subprocess.DEVNULL)
        try:
            wait(lambda:len(list(folder.iterdir()))==2)
            for _ in range(3):
                process.send_signal(signal.SIGINT)
                time.sleep(.3)
            process.wait(20)
            for pid in folder.iterdir():wait(lambda:gone(int(pid.name)))
        finally:
            for pid in (process.pid,*(int(file.name) for file in folder.iterdir())):
                try:os.kill(pid,signal.SIGKILL)
                except ProcessLookupError:pass

    def test_inputs_of_single_packs(self):
        self.assertEqual(app.resolve('03,04'),list(app.MODULES[:5]))
        for selection in ('01','02','03,04','05','06','all'):
            packs=app.resolve(selection)
            self.assertEqual(app.missing_recipes(packs),[])
            inputs=app.required_inputs(packs)
            self.assertTrue({'xd','colo','usum','pbr','sword-base','sword','scarlet-base','scarlet','za-base','za','arceus'}<=set(inputs))
            self.assertEqual('pbr-stages' in inputs,'stadiums' in packs)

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

    def test_two_converters_fetch_the_same_source(self):
        from concurrent.futures import ThreadPoolExecutor
        import threading
        repo=self.dir/'repo'
        repo.mkdir()
        common.git(repo,'init','-q')
        (repo/'ok').write_text('source')
        common.git(repo,'add','ok')
        common.git(repo,'-c','user.name=Test','-c','user.email=test@localhost',
                   '-c','commit.gpgsign=false','commit','-q','-m','initial')
        commit=common.git(repo,'rev-parse','HEAD')
        both,git=threading.Barrier(2,timeout=20),common.git
        def together(path,*args):
            result=git(path,*args)
            if args[0]=='checkout':both.wait()                 # (now both want to store what they fetched)
            return result
        with patch.dict(common.PINS,{'test':('unused',commit)}), patch.object(common,'git',together), ThreadPoolExecutor(2) as pool:
            first,second=[job.result() for job in [pool.submit(common.source,'test',self.args.work,repo) for _ in range(2)]]
        self.assertEqual(first,second)
        self.assertEqual((first/'ok').read_text(),'source')
        self.assertEqual([p.name for p in first.parent.iterdir()],[first.name])


if __name__=='__main__':
    unittest.main()
