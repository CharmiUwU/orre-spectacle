'use strict';

const fs=require('node:fs');
const path=require('node:path');
const os=require('node:os');
const { execFileSync }=require('node:child_process');
const { parseArgs }=require('node:util');
const { createInterface }=require('node:readline/promises');
const { openData, makeVersion }=require('./story.cjs');
const { verify }=require('./verify.cjs');
const repo='https://github.com/chasem-dev/orre-launcher.git';
const release='7cae8a12066973bf1945e0bd88761e4ed4e29b03'; // v0.7.1
const usage='node build.cjs --colo "Colosseum.iso" [--xd "XD.iso"] [--game colosseum|xd|both] [--out "folder"] [--test]';

function disc(file, code) {
  if (!file) throw Error('Missing '+code+' ISO. '+usage);
  const fd=fs.openSync(file,'r');
  try {
    const head=Buffer.alloc(8);
    if (fs.fstatSync(fd).size!==1459978240 || fs.readSync(fd,head)!==8 ||
        head.toString('ascii',0,6)!==code || head[6]!==0 || head[7]!==0)
      throw Error('Expected a full US revision 0 disc image ('+code+'). Check the file and game.');
  } finally { fs.closeSync(fd); }
}

// Pull only the pinned launcher source into a disposable directory. No package
// installation, executable downloads, profile access or writes to game files.
function withSource(fn) {
  const tmp=fs.mkdtempSync(path.join(os.tmpdir(),'orre-stones-'));
  try {
    const git=(...args)=>execFileSync('git',args,{cwd:tmp,encoding:'utf8',
      env:{...process.env,GIT_TERMINAL_PROMPT:'0'},stdio:['ignore','pipe','inherit']}).trim();
    git('init','--quiet');
    git('fetch','--quiet','--depth=1','--no-tags',repo,release);
    if (git('rev-parse','FETCH_HEAD')!==release) throw Error('Unexpected launcher version');
    git('checkout','--quiet','--detach',release);
    return fn(path.join(tmp,'src'));
  } finally { fs.rmSync(tmp,{recursive:true,force:true}); }
}
function describe(report) {
  const lines=['Shadow Stones  /  '+report.game,'',report.edited+' of '+report.teams+' active trainer records edited.',
    report.laterSpecies.length+' different later-generation species in the rotation.','',
    ...Object.entries(report.groups).map(([name,g])=>name+'  '+g.edited+' / '+g.teams),
    '','Boss spoilers below','','Trainer  |  Pokémon  |  Level  |  Held item  |  Shadow',
    ...report.bosses.map(b=>[b.trainer,b.pokemon,b.level,b.item,b.shadow==='added'?'New':'Original'].join('  |  ')),
    '','Unchanged trainer records',...report.protected.map(t=>[t.key,t.trainer,t.reason].join('  |  '))];
  return lines.join('\n')+'\n';
}
function create(src, options) {
  const files=new Map();
  for (const game of options.game==='both'?['colosseum','xd']:[options.game]) {
    const db=openData(src,options.colo,game==='xd'?options.xd:null);
    const {out,report}=makeVersion(db);
    const json=JSON.stringify(out)+'\n';
    const {compiled}=verify(db,json);
    if (options.test) require('./test.cjs').test(db,json);
    console.log(game+' passed • '+report.edited+' trainers • '+report.bosses.length+
      ' stone holders • '+compiled.changes+' compiled edits • 0 skipped');
    files.set('Shadow-Stones.'+game+'-edits.json',json);
    files.set('Snag-guide-'+game+'.html',require('./guide.cjs').fieldGuide(report));
    files.set('Spoilers-'+game+'.txt',describe(report));
  }
  return files;
}
function write(files,parent) {
  const folder=fs.mkdtempSync(path.join(path.resolve(parent),'Shadow Stones - '));
  try {
    for (const [file,text] of files) fs.writeFileSync(path.join(folder,file),text,{flag:'wx'});
    fs.copyFileSync(path.join(__dirname,'README.md'),path.join(folder,'Install.md'));
    fs.copyFileSync(path.join(__dirname,'shadow-stones.svg'),path.join(folder,'shadow-stones.svg'));
    return folder;
  } catch(err) { fs.rmSync(folder,{recursive:true,force:true}); throw err; }
}
function fromTerminal(s) {
  s=s.trim();
  if (s.startsWith('"') && s.endsWith('"')) return s.slice(1,-1);
  if (s.startsWith("'") && s.endsWith("'")) return s.slice(1,-1).replaceAll("'\\''","'");
  return s.replace(/\\(.)/g,'$1');
}
async function ask() {
  const io=createInterface({input:process.stdin,output:process.stdout});
  try {
    const game=({1:'colosseum',2:'xd',3:'both','':'both'})[(await io.question('1  Colosseum    2  XD    3  Both  [3]  ')).trim()];
    if (!game) throw Error('Choose 1, 2 or 3.');
    console.log('Drag each US ISO into this window and press Return. Both games use the Colosseum data tables.');
    const colo=fromTerminal(await io.question('Colosseum ISO   '));
    const xd=game!=='colosseum'?fromTerminal(await io.question('XD ISO          ')):null;
    const out=fromTerminal(await io.question('Output folder   [press Return for this folder]  '))||process.cwd();
    return {game,colo,xd,out};
  } finally { io.close(); }
}
async function main() {
  const string={type:'string'},flag={type:'boolean'};
  const interactive=process.argv.length===2;
  const opts=interactive ? await ask() : parseArgs({options:{colo:string,xd:string,game:string,out:string,help:flag,test:flag}}).values;
  if (opts.help) return console.log(usage);
  opts.game ||= opts.xd ? 'both' : 'colosseum';
  if (!['colosseum','xd','both'].includes(opts.game)) throw Error(usage);
  disc(opts.colo,'GC6E01');
  if (opts.game!=='colosseum') disc(opts.xd,'GXXE01');
  const out=opts.out||process.cwd();
  if (!fs.statSync(out).isDirectory()) throw Error('Choose an existing output folder.');
  console.log('Reading the Orre Launcher 0.7.1 Story editor from GitHub…');
  const files=withSource(src=>create(src,opts));
  const folder=write(files,out);
  console.log('Saved to '+folder+'\nBack up your saves. Follow Install.md, then use Story editor → Import in the matching game.');
  if (interactive && process.platform==='darwin') execFileSync('open',[folder]);
}
if (require.main===module) main().catch(e=>{console.error('Shadow Stones stopped. '+e.message);process.exitCode=1;});
module.exports={disc,create,write,withSource,fromTerminal};
