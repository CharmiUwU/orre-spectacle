// Run Orre's own loader, registry and CPKM compiler against local inputs. No saves are used.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const [launcher, rom, folder, textures, output] = process.argv.slice(2).map(p => path.resolve(p));
if (!folder) throw Error('Usage: node check_pokemon.cjs stock-launcher-source colosseum.iso pokemon [custom-textures]');
const src = file => require(path.join(launcher,'src',file));
const p = src('pokemon-packs');
const g = src('generations');
const port = src('port');
const tables = p.readGameTables(rom);
const built = g.build(tables, {});
const generations = p.generationPokemon(tables, built, {});
assert.deepEqual(generations.problems, []);
const base = p.packTables(tables, built, generations.pokemon);
const loaded = p.loadPacks(folder, base, {ids:{}});
console.log('Orre',require(path.join(launcher,'package.json')).version,loaded.pokemon.length,'read,',loaded.problems.length,'problems');
if (loaded.problems.length) {
  console.error(loaded.problems.slice(0, 14));
  process.exit(1);
}
const count = fs.readdirSync(folder).filter(name => !name.startsWith('.'))
  .reduce((total, pack) => total + fs.readdirSync(path.join(folder,pack))
    .filter(id => fs.existsSync(path.join(folder,pack,id,'pokemon.json'))).length, 0);
assert(count > 0);
assert.equal(loaded.pokemon.length, count);
assert.equal(new Set(loaded.pokemon.map(x => x.id)).size, count);
const own = p.ownRows(tables, built, generations.pokemon, loaded.pokemon);
assert.deepEqual(own.problems, []);
const {moves, rules, types, speciesChanges} = built;
const {bytes} = p.compileWithin({pokemon: [...loaded.pokemon, ...generations.pokemon],
  moves, rules, types, speciesChanges, ownRows:own.rows}, 2047 * 1024 * 1024);
assert.equal(bytes.toString('ascii',0,4), 'CPKM');
assert(bytes.length < 2047 * 1024 * 1024, 'Over 0.7.0 XD limit');
console.log(count,'compiled in',bytes.length,'bytes before any other packs or generation settings');
if (textures) {
  const folders = fs.readdirSync(textures).filter(f => !f.startsWith('.'));
  assert(folders.length > 0);
  for (const f of folders) assert(port.customTexturesPresent(path.join(textures, f)), f);
  assert.equal(port.texturePackFolders({}, '', textures)[0], textures);
  console.log(folders.length, 'custom texture folders recognized');
}
if (output) fs.writeFileSync(output, bytes, {flag:'wx'});
