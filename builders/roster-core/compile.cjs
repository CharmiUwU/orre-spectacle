// Assemble the player-generated model trees with Orre's pack compiler.
'use strict';
const fs = require('node:fs');
const path = require('node:path');
const config = JSON.parse(fs.readFileSync(process.argv[2],'utf8'));
const {lib:L,colo:rom,output:out,usum:USUM,pbr:PBR,models:SWITCH,variants:SWITCH_FORMS,forms:FORMS_B} = config;
const pokemonPacks = require(path.join(L,'pokemon-packs'));
const generations = require(path.join(L,'generations'));
const modelSourcesLib = require(path.join(L,'model-sources'));
const opt={};
const has = dir => fs.existsSync(dir) && fs.readdirSync(dir).some(n => /^\d+$/.test(n));
const settings = {
  battleRules: Number(opt.rules || 7),
  generationPokemon: (opt.gens || '4,5,6,7,9').split(',').map(Number),
  fairyType: true,
  gen4Models: opt.gen4 || (has(PBR) ? 'pbr' : '3ds'),
  laterModels: '3ds',
  ownModels: opt.own || 'original'
};
const sources = modelSourcesLib.resolve(settings, { pbr: has(PBR), usum: has(USUM), ownLooks: true });
const folderOf = source => source === 'pbr' ? PBR : source === '3ds' ? USUM : null;
const looks = {
  sources: Object.fromEntries([4, 5, 6, 7, 9].map(n => [n, sources[n] ?? '3ds'])),
  modelsDirectories: Object.fromEntries([4, 5, 6, 7, 9].map(n => [n, n === 9 ? SWITCH : folderOf(sources[n])])),
  formsDirectory: SWITCH_FORMS, ownDirectory: null, ownSource: 'original' /* (final-1's rows) */, dollImages: { face: null, body: null }, listing: false
};

const tables = pokemonPacks.readGameTables(rom);
const built = generations.build(tables, settings);
const fromGenerations = pokemonPacks.generationPokemon(tables, built, looks);
const own = pokemonPacks.ownRows(tables, built, fromGenerations.pokemon, []);
const pokemon = fromGenerations.pokemon;
if (!has(PBR)) { console.error('no Battle Revolution models in ' + PBR); process.exit(1); }
const ownLooks = pokemonPacks.ownModels(tables, PBR).filter(p=>p.id!==329 && p.id!==370);   // (always: this script's point)
const forms = pokemonPacks.formModels(tables, FORMS_B, pokemon, { female3ds: national => modelSourcesLib.sourceOf(sources, national) === '3ds' });
{ // (megas2) a form row's Mega under the row's own number
  const contract = {megas:require('./routing.json')};
  const byName = new Map(pokemon.filter(p => p.national >= generations.FIRST_FORM).map(p => [generations.formFile(p.national)?.species[p.national]?.name, p]));
  let filed = 0;
  for (const m of contract.megas) {
    const row = byName.get(m.start.species);
    if (!row || m.start.form) continue;   /* (a base row's Mega, or Magearna's Original Color: a look of its base row) */
    const entries = forms.filter(f => f.national === m.national && f.form === m.pack.form && f.kind === 'mega');
    if (!entries.length) { console.log(`${m.name}: no look in this farm (National ${m.national} form ${m.pack.form}): nothing to file`); continue; }
    if (entries.length !== 1) { console.error(`${m.name}: ${entries.length} pack entries of National ${m.national} form ${m.pack.form}`); process.exit(1); }
    forms.push({ ...entries[0], id: row.id }); filed++;
    console.log(`filed ${m.name} (National ${m.national} form ${m.pack.form}) under ${m.start.species}'s row too (launcher ${row.national}, id ${row.id})`);
  }
  console.log(`megas2: ${filed} Megas filed under their form rows`);
}
for (const p of [...fromGenerations.problems, ...own.problems]) throw Error(`problem: ${p.pack}${p.entry ? '/' + p.entry : ''}: ${p.message}`);

// The selectable Battle Bond row needs the normal Ash portrait and the
// 90-frame introduction for both regular and shiny models.
const owner=pokemon.find(p=>p.id===887);
const ash=forms.find(p=>p.id===684 && p.form===2);
if(!owner || !ash)throw Error('Battle Bond form mapping missing');
owner.forms=(owner.forms || []).filter(f=>f.form!==1);
const reveal={
  ...ash, id:887, form:1,
  model: fs.readFileSync(path.join(config.reveal,'model.pkx')),
  modelShiny: fs.readFileSync(path.join(config.reveal,'model-shiny.pkx'))
};
const old=forms.findIndex(f=>f.id===887 && f.form===1);
if(old>=0)forms[old]=reveal;
else forms.push(reveal);
const contents = { pokemon, moves: built.moves, rules: built.rules, ownRows: own.rows, relearner: false, looks: ownLooks,
  types: built.types, speciesChanges: built.speciesChanges, forms };
const limit = 3 * 1024 ** 3;
const { bytes, withLooks } = pokemonPacks.compileWithin(contents, limit);
if (withLooks) console.log(`own models left out: with them the file would be ${withLooks} bytes (limit ${limit})`);
if (bytes.length > limit) { console.error(`too big: ${bytes.length} > ${limit}`); process.exit(1); }
fs.mkdirSync(path.dirname(out), { recursive: true });
{ // (in slices: one write of 2 GiB or more fails on macOS)
  const fd = fs.openSync(out, 'wx');
  for (let at = 0; at < bytes.length; at += 1 << 28) fs.writeSync(fd, bytes, at, Math.min(1 << 28, bytes.length - at));
  fs.closeSync(fd);
}
const count = kind => forms.filter(f => f.kind === kind).length;
console.log(`wrote ${out}: ${bytes.length} bytes; ${pokemon.length} later-generation Pokémon, ${built.moves.length} new moves, ` +
  `rules generation ${built.rules?.generation} (features ${built.rules?.features?.toString(16)}), ${own.rows.length} own rows, ` +
  `${count('mega')} Mega/Primal forms, ${count('battle')} battle forms, ${count('form')} other forms, ${count('female')} female; sources ${JSON.stringify(sources)}`);
