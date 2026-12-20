'use strict';
// rows4.js: final-4's new species rows, as entries of the launcher's generations/gen9.json (its scripts/generation-data/gen9.js
// makes that file's; these are appended after its last form row, 11161, so no existing number moves). From Pokemon Showdown's
// data (@pkmn/dex 0.11.2, MIT). Writes data/gen9-final-4/rows.json and a patched copy of the generations folder
// (data/gen9-final-4/generations: links to the launcher's files, gen9.json with the rows) for the tables script.
// usage (in data/gen9-work, which has @pkmn/dex): node rows4.js
const fs = require('node:fs'), path = require('node:path');
const { Dex } = require('@pkmn/dex');
const GEN = path.join(__dirname, 'generations'), OUT = __dirname;
const g9 = JSON.parse(fs.readFileSync(`${GEN}/gen9.json`, 'utf8')), g7 = JSON.parse(fs.readFileSync(`${GEN}/gen7.json`, 'utf8'));
const dex = Dex.forGen(9), dex8 = Dex.forGen(8);
// in this order: a row's number is its place here
const ROWS = ['Squawkabilly-Blue', 'Maushold-Four', 'Tatsugiri-Droopy', 'Tatsugiri-Stretchy', 'Dudunsparce-Three-Segment', 'Gimmighoul-Roaming',
  'Zarude-Dada', 'Zacian-Crowned', 'Zamazenta-Crowned', 'Palafin-Hero', 'Meltan', 'Melmetal'];
const EXTRA_MOVES = { 'Zacian-Crowned': ['Behemoth Blade'], 'Zamazenta-Crowned': ['Behemoth Bash'] };
const FIRST = 11162;
const statsOf = s => ({ hp: s.baseStats.hp, attack: s.baseStats.atk, defense: s.baseStats.def, spAttack: s.baseStats.spa, spDefense: s.baseStats.spd, speed: s.baseStats.spe });
const genderOf = s => s.gender === 'N' ? 'genderless' : s.gender === 'M' ? 0 : s.gender === 'F' ? 100 : (s.genderRatio ? s.genderRatio.F * 100 : 50);
const playable = new Set([...Object.keys(g7.moves), ...Object.keys(g9.moves)].map(Number));
const KINDS = { M: 'tm', T: 'tutor', E: 'egg' };
async function learnset(d, id) {
  const data = await d.learnsets.get(id);
  for (const gen of ['9', '8']) {
    const levels = new Map(), other = { tm: new Set(), tutor: new Set(), egg: new Set() };
    for (const [m, sources] of Object.entries(data?.learnset || {})) {
      const move = d.moves.get(m);
      if (!move.exists || !playable.has(move.num)) continue;
      for (const s of sources) {
        if (s[0] !== gen) continue;
        if (s[1] === 'L') levels.set(move.num, Math.min(levels.get(move.num) ?? 100, Number(s.slice(2)) || 1));
        else if (KINDS[s[1]]) other[KINDS[s[1]]].add(move.num);
      }
    }
    if (levels.size) {
      const sorted = set => [...set].sort((a, b) => a - b);
      return { levelUp: [...levels].map(([move, level]) => [level, move]).sort((a, b) => a[0] - b[0] || a[1] - b[1]), tm: sorted(other.tm), tutor: sorted(other.tutor), egg: sorted(other.egg) };
    }
  }
  return null;
}
(async () => {
  const rows = {};
  for (const [i, name] of ROWS.entries()) {
    let s = dex.species.get(name); if (!s.exists) s = dex8.species.get(name);
    if (!s.exists) throw new Error(name);
    const base = dex.species.get(s.baseSpecies), baseEntry = g9.species[base.num];
    let learned = baseEntry ? { levelUp: baseEntry.levelUp, tm: baseEntry.tm, tutor: baseEntry.tutor, egg: baseEntry.egg } : await learnset(dex8, s.id) || await learnset(dex, s.id);
    if (!learned) throw new Error('no moves: ' + name);
    for (const m of EXTRA_MOVES[name] || []) { const n = dex.moves.get(m).num; if (!g9.moves[n]) throw new Error(m); learned = { ...learned, levelUp: [[1, n], ...learned.levelUp.filter(([, x]) => x !== n)] }; }
    const total = Object.values(s.baseStats).reduce((a, b) => a + b, 0);
    rows[FIRST + i] = { name: s.name, gameName: baseEntry?.gameName || base.name /* (its base's name in the game, shortened as its base's is) */, formOf: base.num, ...(s.forme ? { forme: s.forme, folder: s.forme.toLowerCase() } : { ownSpecies: true }),
      types: s.types, stats: statsOf(s), abilities: [s.abilities[0], s.abilities[1]].filter(Boolean), ...(s.abilities.H ? { hidden: s.abilities.H } : {}),
      gender: genderOf(s), height: s.heightm, weight: s.weightkg, eggGroups: s.eggGroups, evolutions: [], ...learned,
      catchRate: 45, baseExp: Math.round(total / 3), baseFriendship: 50, growthRate: 'mediumSlow', evYield: { hp: 0, attack: 0, defense: 0, speed: 0, spAttack: 0, spDefense: 0 }, placeholders: true };
  }
  fs.mkdirSync(`${OUT}/generations`, { recursive: true });
  fs.writeFileSync(`${OUT}/rows.json`, JSON.stringify({ first: FIRST, last: FIRST + ROWS.length - 1, rows }, null, 1));
  const patched = { ...g9, forms: [g9.forms[0], FIRST + ROWS.length - 1], ownForms: [g9.ownForms[0], FIRST + ROWS.length - 1], species: { ...g9.species, ...rows } };
  // (the tables script names a row's base from this file: Meltan's and Melmetal's own names, for it only; the game's rows are 810 on)
  for (const [n, e] of Object.entries(rows)) if (e.ownSpecies) patched.species[e.formOf] = { name: e.name, ownSpeciesRow: Number(n) };
  fs.writeFileSync(`${OUT}/generations/gen9.json`, JSON.stringify(patched) + '\n');
  for (const [n, e] of Object.entries(rows)) console.log(n, e.name, '|', e.gameName, '| of', e.formOf, e.folder || '-', e.types.join('/'), Object.values(e.stats).join('/'), e.abilities.join(','), e.hidden || '', 'gender', e.gender, 'moves', e.levelUp.length, e.tm.length, e.tutor.length, e.egg.length);
})().catch(e => { console.error(e); process.exit(1); });
