// Convert the owner's local 11g model libraries to regular Orre Pokédex folders.
// The editor gives each entry its own persistent ID. Never supply engine row IDs.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync}=require('node:child_process');
const assert = require('node:assert/strict');
const join = path.join;
const read = file => JSON.parse(fs.readFileSync(file, 'utf8'));
const write = (file, data) => fs.writeFileSync(file, JSON.stringify(data, null, 2) + '\n', {flag:'wx'});
const files = ['model.pkx', 'model-shiny.pkx', 'face.png', 'face-shiny.png', 'body.png', 'body-shiny.png'];
const statFields = ['hp', 'attack', 'defense', 'spAttack', 'spDefense', 'speed'];
const stats = values => Object.fromEntries(statFields.map((key, i) => [key, values[i]]));
function copy(file, target) {
  fs.copyFileSync(file, target, fs.constants.COPYFILE_FICLONE | fs.constants.COPYFILE_EXCL);
}
const labels = {
  ash: 'Ash form', mega: 'Mega and Primal forms', za: 'Z-A Mega forms',
  max: 'G-Max forms', special: 'Battle forms', regional: 'Alternate forms',
  later: 'Generations 8 and 9', variants: 'Later regional and alternate forms'
};
const {launcher:stock, colo:rom, stock:output, packs:selection, tables:scratch, farm, gmax, recipes, za_models, voices} = read(process.argv[2]);
const wants = group => selection.includes('stock-'+group);
const packs = require(join(stock, 'src/pokemon-packs'));
const tables = packs.readGameTables(rom);
const stockGen = require(join(stock, 'src/generations'));
const known = stockGen.laterNames(stockGen.build(tables, {}));
const laterModels = join(farm, 'models-all');
const counts = {};
const substitutions = read(join(scratch, 'generations/gen9-colosseum.json')).abilities;
const supported = ability => ability && (tables.abilities.has(ability.toLowerCase().replace(/[^a-z0-9]/g, '')) ||
  known.ability(ability));
const folderOf = (root, number, form) => join(root, String(number), 'forms', form);
function emit(group, id, spec, dir, number) {
  if (!wants(group)) return;
  const folder = join(output, 'orre-' + group);
  if (!counts[group]) {
    fs.mkdirSync(folder, {recursive:true});
    write(join(folder, 'pack.json'), {name:labels[group], author:'Orre Spectacle', credits:'Local conversion for Orre Launcher'});
    counts[group] = 0;
  }
  const dest = join(folder, id);
  fs.mkdirSync(dest);
  assert(dir && /^[a-z0-9_-]+$/.test(id), 'Missing model or invalid ID ' + id);
  write(join(dest, 'pokemon.json'), spec);
  for (const file of files) {
    copy(join(dir,file), join(dest,file));
  }
  if (voices) {
    const candidates = [join(voices,'models-all',String(number),'cry.wav')];
    if(group==='variants') candidates.unshift(join(voices,path.relative(farm,dir),'cry.wav'));
    const cry=candidates.find(p=>fs.existsSync(p));
    if(cry) {
      const target=join(dest,'cry.wav');
      try {
        packs.readCry(fs.readFileSync(cry));
        copy(cry,target);
      } catch(error) {
        if (!error.message.includes('longer than 4 seconds')) throw error;
        execFileSync('ffmpeg',['-nostdin','-v','error','-n','-i',cry,'-t','3.99','-ar','32000',
                     '-af','afade=t=out:st=3.93:d=0.06','-ac','1','-c:a','pcm_s16le',target]);
        packs.readCry(fs.readFileSync(target));
      }
    }
  }
  counts[group]++;
}

// Use the project's existing Gen 9 authoring logic to choose disc-compatible
// bases, learnsets and ability substitutes. Only JSON and art go into the packs.
function laterSpecies() {
  const db = join(scratch, 'generations/gen9.json');
  const source = read(db);
  // Two redirect rows point at the actual species definitions.
  for (const entry of Object.values(source.species)) if (entry.ownSpeciesRow) entry.evolutions = [];
  fs.writeFileSync(db, JSON.stringify(source));
  const gen = require(join(scratch, 'generations'));
  const built = gen.build(tables, {});
  const lookup = gen.laterNames(built);
  const byNumber = new Map();
  for (const [id, entry] of Object.entries(source.species)) {
    const n = Number(id);
    if (entry.ownSpecies) continue;
    const variant = !!entry.formOf;
    const number = Number(entry.formOf || n);
    const original = source.species[entry.ownSpeciesRow] || entry;
    const {spec} = gen.oneSpecies(tables, built, entry.ownSpeciesRow || n, lookup);
    const {national, rowNational, ...out} = spec;
    out.types = original.types;
    const abilities = original.abilities.map(a => supported(a) ? a : substitutions[a]).filter(supported);
    delete out.abilities;
    if (abilities.length) out.abilities = [...new Set(abilities)].slice(0, 2);
    out.description = original.name;
    if (variant) out.form = entry.forme || entry.folder;
    // Targets must be names in the same pack. Avoid dangling IDs when groups are installed separately.
    out.evolutions = variant ? [] : spec.evolutions.flatMap(e => {
      const next = Number(String(e.into).replace(/^generation:/, ''));
      return next >= 808 && next <= 1025 ? [{...e, into:'dex-' + next}] : [];
    });
    if (!variant) byNumber.set(n, out);
    const dir = variant ? folderOf(join(farm, 'forms-overlay-all'), number, entry.folder)
                        : join(laterModels, id);
    emit(variant ? 'variants' : 'later', 'dex-' + id, out, dir, number);
  }
  return byNumber;
}

  fs.mkdirSync(output, {recursive:true});
  const later = laterSpecies();
  function fixed(group, number, form, dir) {
    const spec = number <= 807 ? {base:number} : {...later.get(number)};
    assert(spec.base, 'Missing base for ' + number);
    spec.form = form.name;
    spec.description = form.name + ' (fixed form)';
    spec.evolutions = [];
    if (form.stats) spec.stats = stats(form.stats);
    if (form.types) spec.types = form.types;
    for (const field of ['height', 'weight']) if (form[field] > 0) spec[field] = form[field];
    emit(group, number + '-' + form.folder, spec, dir, number);
  }
  if (wants('za') && wants('mega')) {
    // These three older Megas have revised models in the Z-A update.
    for (const num of [254,260,384]) {
      const root=join(za_models,'forms-b',String(num),'forms');
      const keys=fs.readdirSync(root);
      assert.equal(keys.length,1);
      const dest=join(output,'orre-mega',num+'-'+keys[0]);
      for (const file of files) {
        assert(fs.statSync(join(dest,file)).isFile());
        fs.copyFileSync(join(root,keys[0],file),join(dest,file),fs.constants.COPYFILE_FICLONE);
      }
    }
  }
  if (wants('za')) {
    for (const entry of read(join(scratch, 'generations/gen9-megas.json')).forms) {
      const folder = entry.name.toLowerCase().replace(/[()]/g, '').replace(/[^a-z0-9]+/g, '-');
      const dir = [za_models,farm].map(root => folderOf(join(root,'forms-b'),entry.national,folder))
        .find(dir => fs.existsSync(join(dir,'model.pkx')));
      fixed('za',entry.national,{...entry,folder},dir);
    }
  }
  if (wants('max')) {
    const names = read(join(recipes,'max-forms/names.json'));
    for (const {national:n, sub} of read(join(recipes,'gmax-models/targets.json'))) {
      if (n === 890) continue;
      const folder = path.basename(sub);
      const name = 'Gigantamax '+names[n] + (folder.endsWith('rapid-strike') ? ' (Rapid Strike)' : '');
      fixed('max',n,{name,folder},join(gmax,sub));
    }
  }
  for (const [group,expected] of Object.entries({later:218,variants:66,max:33,za:49}))
    if (wants(group)) assert.equal(counts[group],expected,group);
  console.log('Generated Pokédex entries',counts);
