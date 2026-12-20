// Write locally converted models to regular Orre Pokédex folders.
// The editor gives each entry its own persistent ID. Never supply engine row IDs.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const {execFileSync} = require('node:child_process');
const assert = require('node:assert/strict');
const join = path.join;
const read = file => JSON.parse(fs.readFileSync(file, 'utf8'));
const write = (file, data) => fs.writeFileSync(file, JSON.stringify(data, null, 2) + '\n', {flag:'wx'});
const files = ['model.pkx', 'model-shiny.pkx', 'face.png', 'face-shiny.png', 'body.png', 'body-shiny.png'];
const statFields = ['hp', 'attack', 'defense', 'spAttack', 'spDefense', 'speed'];
const stats = values => Object.fromEntries(statFields.map((key, i) => [key, values[i]]));
const slug = name => name.toLowerCase().replace(/[()]/g, '').replace(/[^a-z0-9]+/g, '-');
function copy(file, target) {
  if (process.platform === 'darwin' && file.endsWith('.pkx')) {
    assert(!fs.existsSync(target));
    execFileSync('/bin/cp', ['-c', fs.realpathSync(file), target]);
  } else {
    fs.copyFileSync(file, target, fs.constants.COPYFILE_FICLONE | fs.constants.COPYFILE_EXCL);
  }
}

const labels={ash:'Ash form',mega:'Mega and Primal forms',special:'Battle forms',regional:'Alternate forms'};
const [stock,models,patches,output,...wanted]=process.argv.slice(2);
const packs=require(join(stock,'src/pokemon-packs'));
const counts={};
function emit(group, id, spec, dir, number) {
  const folder = join(output, 'orre-' + group);
  if (!counts[group]) {
    fs.mkdirSync(folder, {recursive:true});
    write(join(folder, 'pack.json'), {name:labels[group], author:'Orre Spectacle', credits:'Local 11g conversion for Orre Launcher'});
    counts[group] = 0;
  }
  const dest = join(folder, id);
  fs.mkdirSync(dest);
  assert(dir && /^[a-z0-9_-]+$/.test(id), 'Missing model or invalid ID ' + id);
  write(join(dest, 'pokemon.json'), spec);
  for (const file of files) {
    let source = join(dir, file);
    if (group === 'ash' && file.endsWith('.pkx')) {
      source = join(patches, file);
    }
    copy(source, join(dest, file));
  }
  const cry = [dir, join(models, String(number))]
    .map(p => join(p, 'cry.wav')).find(p => fs.existsSync(p));
  if (cry) {
    const out = join(dest, 'cry.wav');
    try {
      packs.readCry(fs.readFileSync(cry));
      copy(cry, out);
    } catch (error) {
      if (!error.message.includes('longer than 4 seconds')) throw error;
      execFileSync('ffmpeg', ['-nostdin', '-v', 'error', '-n', '-i', cry, '-t', '3.99', '-ar', '32000',
        '-af', 'afade=t=out:st=3.93:d=0.06', '-ac', '1', '-c:a', 'pcm_s16le', out]);
      packs.readCry(fs.readFileSync(out));
    }
  }
  counts[group]++;
}

  function fixed(group, number, form, dir) {
    const spec = {base:number};
    assert(spec.base, 'Missing base for ' + number);
    spec.form = form.name;
    spec.description = form.name + ' (fixed form)';
    spec.evolutions = [];
    if (form.stats) spec.stats = stats(form.stats);
    if (form.types) spec.types = form.types;
    for (const field of ['height', 'weight']) if (form[field] > 0) spec[field] = form[field];
    emit(group, number + '-' + form.folder, spec, dir, number);
  }
  for (const num of fs.readdirSync(models).sort()) {
    const index = join(models, num, 'forms/forms.json');
    if (!fs.existsSync(index)) continue;
    for (const form of read(index)) {
      if (!form.stats || form.female) continue;
      const group = form.folder === 'ash-greninja' ? 'ash'
        : ({mega:'mega', form:'regional', battle:'special'})[form.kind];
      assert(group, form.name);
      if (wanted.includes(group)) fixed(group, Number(num), form, join(models,num,'forms',form.folder));
    }
  }

for (const group of wanted) assert.equal(counts[group],{ash:1,regional:91,mega:50,special:6}[group]);
console.log('Stock packs',counts);
