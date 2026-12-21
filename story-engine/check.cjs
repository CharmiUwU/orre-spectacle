// Verify Orre's real source selection and game-run command without touching its settings.
// Usage: node check.cjs launcher-source folder game [new-checkout local-decomp]
const path = require('node:path');
const fs = require('node:fs');
const assert = require('node:assert/strict');
const cp = require('node:child_process');
const [,, folder, target, mode, dest, local] = process.argv;
assert(['xd','colosseum'].includes(mode));
const launcher=path.resolve(folder), battle=path.resolve(target), xd=mode==='xd';
const src = file => require(path.join(launcher, 'src', file));
const game = src('game-version');
const port = src('port');
const resolver = src('game-source');
const release = src(xd?'xd-release.json':'game-release.json');
const repository = path.join(battle, 'Shadow-Stones-'+mode+'.git');
const capture = async (cmd, args, cwd, env) =>
  cp.execFileSync(cmd, args, { cwd, env, encoding: 'utf8', stdio: ['ignore', 'pipe', 'pipe'] }).trim();
const run = async (cmd, args, opts) => capture(cmd, args, opts.cwd, opts.env);

async function check() {
  const override = resolver.normalizeOverride({port: {repository, ref: 'shadow-stones'}}, release);
  const source = await resolver.resolve(override, {capture, release});
  assert.equal(source.game || 'colosseum', mode);
  assert.equal(source.repository, repository);
  assert.equal(source.decomp, xd?'919b71308ac76bf788b5ad8b67c8f7830793eaf1':'c2684d5dfc059603c7cb4c0063a9c383b5de8111');
  assert.equal(source.commit, await capture('git', ['-C', repository, 'rev-parse', 'HEAD']));
  const cleared = resolver.normalizeOverride({port:null,decomp:null}, release);
  assert.equal(cleared, null);
  const restored = await resolver.resolve(cleared, {capture,release});
  assert.deepEqual(restored, release);
  assert.notEqual(restored.repository, repository);
  assert.equal((await resolver.resolve(override, {capture,release})).commit, source.commit);
  if (dest) {
    assert(local && !fs.existsSync(dest), 'Use a new test directory and a local decomp');
    const snapshot = {...source, decompRepository:local};
    await game.checkout(dest, {source:snapshot, capture, run, env:process.env});
    assert(game.matchesSource(dest, snapshot));
    const cmd = port.buildCommand(dest, process.platform, {}, mode);
    assert.equal(cmd.env.COLO_GAME || 'colosseum', mode);
    const play = port.gameRunCommand(dest, 'test.iso', process.platform, {}, undefined, mode);
    assert.equal(play.command, path.join(dest,'build',mode));
    assert.equal(play.cwd, dest);
    assert.deepEqual(play.args, ['test.iso']);
  }
  console.log('Orre', require(path.join(launcher,'package.json')).version, source.version, mode, 'source and rollback resolution verified');
}
check().catch(err => { console.error(err.message); process.exitCode = 1; });
