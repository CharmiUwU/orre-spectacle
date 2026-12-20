'use strict';

// Makes src/generations/gen9.json and gen9-colosseum.json: generations 8 and 9's Pokémon (Sword and Shield, Legends:
// Arceus, Scarlet and Violet: #810 Grookey to #1025 Pecharunt), their forms with stats, types or abilities of their own
// (the Galarian, Hisuian and Paldean forms, and the other forms a battle tells apart), and their moves, from Pokémon
// Showdown's generation 9 data (@pkmn/dex, MIT). One file for both, as gen6.json holds generation 5's. No Dynamax,
// Gigantamax or Terastallization: no Max Moves, no G-Max forms, no Tera forms.
//   - Pokémon: types, base stats, abilities and hidden ability, height, weight, egg groups, gender, evolutions among
//     themselves, and their level-up, TM, tutor and egg moves as Scarlet and Violet have them (as Sword and Shield
//     have them for one Scarlet and Violet left out). What Showdown hasn't (catch rate, base experience, EV yield,
//     growth rate, friendship) isn't in battles: each has 45, its base stat total / 3, none, medium slow and 50,
//     written as such (`placeholders`). Each new Pokémon whose looks aren't made yet borrows a relative's (`looksLike`:
//     its pre-evolution's or regional cousin's, among the first seven generations'), else Substitute's doll.
//   - Numbers: a species 80 past its National number in the game's rows (#810 is 890, right after generation 7's forms'
//     rows, 878-889); a form its row plus 10000, its rows from 1106 on (src/generations.js FIRST_GEN9_FORM_ROW).
//   - Moves: each new one (#743 on) with its own numbers; how the game plays it is gen9-colosseum.json's, made here by
//     the port's rule for a move the game lacks: it plays as the closest move the game has (its effect, with the new
//     move's own type, power, accuracy, PP, priority, range and added-effect chance), `exact` when that effect is the
//     move's own, and null (left out of every learnset) when nothing is close. The closest move is found by comparing
//     Showdown's data (what a move does: its category, added effects, stat changes, drain, recoil, hits, switching,
//     priority, critical hits, healing, protection, weather) with every move the game plays under generation 7's rules,
//     then a short list below fixes those whose code Showdown's data doesn't show (Thunderclap is Sucker Punch).
//   - Abilities: every ability to #310 by its own number; a new one is played as one the game has under generation 7's
//     rules (gen9-colosseum.json `abilities`, the list below), or as Illuminate, which does nothing in battle, where
//     nothing is close.
// Make gen7.js's first.
//
// usage: NODE_PATH=<a folder with @pkmn/dex 0.11.2> node gen9.js
const fs = require('node:fs');
const path = require('node:path');
const { Dex } = require('@pkmn/dex');

const OUT = path.join(__dirname, 'generations');
const FIRST_NEW_SPECIES = 810, LAST_SPECIES = 1025, FIRST_NEW_MOVE = 743, LAST_MOVE = 920, LAST_ABILITY = 310;
const FIRST_FORM = 10000, SPECIES_OFFSET_9 = 80, FIRST_GEN9_FORM_ROW = LAST_SPECIES + SPECIES_OFFSET_9 + 1;
const KINDS = { M: 'tm', T: 'tutor', E: 'egg', S: 'event' };
const FLAG_MAP = { contact: 'contact', protect: 'protect', reflectable: 'reflectable', snatch: 'snatch', mirror: 'mirror', sound: 'sound' };
const RANGES = { normal: 'RANGE_SINGLE_TARGET', any: 'RANGE_SINGLE_TARGET', self: 'RANGE_USER', allAdjacentFoes: 'RANGE_ADJACENT_OPPONENTS',
  allAdjacent: 'RANGE_ALL_ADJACENT', allySide: 'RANGE_USER_SIDE', foeSide: 'RANGE_OPPONENT_SIDE', all: 'RANGE_FIELD',
  adjacentAlly: 'RANGE_ALLY', adjacentAllyOrSelf: 'RANGE_USER_OR_ALLY', randomNormal: 'RANGE_RANDOM_OPPONENT', scripted: 'RANGE_SINGLE_TARGET_SPECIAL',
  allies: 'RANGE_USER_SIDE', adjacentFoe: 'RANGE_SINGLE_TARGET' };
const NEUTRAL_ABILITY = 'Illuminate';
// The disc's own spelling of the moves later games renamed (the game's tables find a move by it)
const DISC_NAMES = { 'Double Slap': 'DoubleSlap', 'Thunder Punch': 'ThunderPunch', 'Vise Grip': 'ViceGrip', 'Sand Attack': 'Sand-Attack',
  'Sonic Boom': 'SonicBoom', 'Bubble Beam': 'BubbleBeam', 'Solar Beam': 'SolarBeam', 'Poison Powder': 'PoisonPowder',
  'Thunder Shock': 'ThunderShock', 'Self-Destruct': 'Selfdestruct', 'Soft-Boiled': 'Softboiled', 'High Jump Kick': 'Hi Jump Kick',
  'Feint Attack': 'Faint Attack', 'Dynamic Punch': 'DynamicPunch', 'Dragon Breath': 'DragonBreath', 'Extreme Speed': 'ExtremeSpeed',
  'Ancient Power': 'AncientPower', 'Smelling Salts': 'SmellingSalt', 'Feather Dance': 'FeatherDance', 'Grass Whistle': 'GrassWhistle',
  'Frenzy Plant': 'Solid Plant' };

// Forms of the first seven generations' Pokémon that are Pokémon of these games' (regional forms and the like)
const OLD_FORMS = /^(Galar|Hisui|Paldea-Combat|Paldea-Blaze|Paldea-Aqua|Paldea|Origin|White-Striped|Bloodmoon)$/;
// Forms that change nothing a battle sees, or come only in battle (the engine's), or need Dynamax or Terastallization
const SKIP_FORMS = /Gmax|Totem|Tera|Stellar|Eternamax|Mega|Primal|Antique|Masterpiece|Artisan|Four|Three-Segment|Curly|Droopy|Stretchy|Roaming$/;

// The game's names are ten letters at most (a nickname's room): these Pokémon's are shortened by hand
const SHORT = {
  Corviknight: 'CORVKNIGHT', Corvisquire: 'CORVSQUIRE', Barraskewda: 'BARRASKEWD', Centiskorch: 'CENTSKORCH', Polteageist: 'POLTGEIST',
  Stonjourner: 'STONJORNER', Dracozolt: 'DRACOZOLT', Arctozolt: 'ARCTOZOLT', Dracovish: 'DRACOVISH', Arctovish: 'ARCTOVISH',
  Squawkabilly: 'SQWKABILLY', Brambleghast: 'BRAMBLGHST', Kilowattrel: 'KILOWATREL', 'Roaring Moon': 'ROARNGMOON',
  'Walking Wake': 'WALKNGWAKE', 'Gouging Fire': 'GOUGNGFIRE', 'Iron Boulder': 'IRONBOULDR', 'Iron Jugulis': 'IRONJUGULS',
  'Iron Valiant': 'IRONVALINT', 'Iron Leaves': 'IRONLEAVES', 'Sandy Shocks': 'SANDYSHOCK', 'Slither Wing': 'SLITHRWING',
  'Flutter Mane': 'FLUTTRMANE', 'Brute Bonnet': 'BRUTEBONNT', 'Scream Tail': 'SCREAMTAIL', 'Great Tusk': 'GREAT TUSK',
  'Iron Treads': 'IRONTREADS', 'Iron Bundle': 'IRONBUNDLE', 'Iron Thorns': 'IRONTHORNS', 'Iron Hands': 'IRON HANDS',
  'Iron Moth': 'IRON MOTH', 'Iron Crown': 'IRON CROWN', 'Raging Bolt': 'RAGNG BOLT', Dudunsparce: 'DUDUNSPRCE',
  Poltchageist: 'POLTCHGEST', Fezandipiti: 'FEZANDIPTI', Basculegion: 'BASCULEGN', Crabominable: 'CRABMINABL',
  'Mr. Rime': 'MR. RIME', "Sirfetch'd": "SIRFETCH'D", Blacephalon: 'BLACEPHALN', Grimmsnarl: 'GRIMMSNARL'
};
// A move's name in twelve letters, its spaces kept: cut at twelve ("Kowtow Cleave" KOWTOW CLEAV), unless that leaves
// less than three letters of its last word, when its longest word loses letters instead ("Population Bomb" POPULAT BOMB)
const shortMoveName = name => {
  const upper = name.toUpperCase().replace(/-/g, ' ').replace(/\s+/g, ' ').trim();
  const cut = upper.slice(0, 12).trimEnd();
  if (cut.length - cut.lastIndexOf(' ') - 1 >= 3) return cut;
  const words = upper.split(' ');
  while (words.join(' ').length > 12) {
    const longest = Math.max(...words.map(w => w.length));
    if (longest <= 1) break;
    const i = words.map(w => w.length).lastIndexOf(longest);
    words[i] = words[i].slice(0, -1);
  }
  return words.join(' ').slice(0, 12);
};
const plainName = name => name.replace(/\u2019/g, "'");   // (Showdown's curly apostrophe: Farfetch’d)
const gameName = name => SHORT[plainName(name)] || plainName(name).toUpperCase().slice(0, 10);

// Who lends a new Pokémon its looks until its own model is made: a relative among the first seven generations' (its
// pre-evolution, its regional cousin, the Pokémon it's a Paradox or a variant of). The rest are Substitute's doll.
const LOOKS = {
  Perrserker: 'Persian', Cursola: 'Corsola', "Sirfetch'd": "Farfetch'd", 'Mr. Rime': 'Mr. Mime', Runerigus: 'Cofagrigus',
  Obstagoon: 'Linoone', Wyrdeer: 'Stantler', Kleavor: 'Scyther', Ursaluna: 'Ursaring', Basculegion: 'Basculin', Sneasler: 'Sneasel',
  Overqwil: 'Qwilfish', Enamorus: 'Landorus', Annihilape: 'Primeape', Clodsire: 'Quagsire', Farigiraf: 'Girafarig',
  Dudunsparce: 'Dunsparce', Kingambit: 'Bisharp', 'Great Tusk': 'Donphan', 'Scream Tail': 'Jigglypuff', 'Brute Bonnet': 'Amoonguss',
  'Flutter Mane': 'Misdreavus', 'Slither Wing': 'Volcarona', 'Sandy Shocks': 'Magneton', 'Iron Treads': 'Donphan',
  'Iron Bundle': 'Delibird', 'Iron Hands': 'Hariyama', 'Iron Jugulis': 'Hydreigon', 'Iron Moth': 'Volcarona', 'Iron Thorns': 'Tyranitar',
  'Roaring Moon': 'Salamence', 'Iron Valiant': 'Gardevoir', 'Walking Wake': 'Suicune', 'Iron Leaves': 'Virizion',
  'Gouging Fire': 'Entei', 'Raging Bolt': 'Raikou', 'Iron Boulder': 'Terrakion', 'Iron Crown': 'Cobalion', Wooper: 'Wooper',
  Zacian: 'Lucario', Zamazenta: 'Lucario', Regieleki: 'Regice', Regidrago: 'Regirock', Glastrier: 'Rapidash', Spectrier: 'Rapidash'
};

function genderOf(species) {
  if (species.gender === 'N') return 'genderless';
  if (species.gender === 'M') return 0;
  if (species.gender === 'F') return 100;
  return Math.round((species.genderRatio?.F ?? 0.5) * 1000) / 10;
}
const statsOf = s => ({ hp: s.baseStats.hp, attack: s.baseStats.atk, defense: s.baseStats.def, spAttack: s.baseStats.spa,
  spDefense: s.baseStats.spd, speed: s.baseStats.spe });
const abilitiesOf = s => [s.abilities[0], s.abilities[1]].filter(Boolean);
const hiddenOf = s => s.abilities.H || s.abilities.S;

function moveFields(move) {
  const damaging = move.category !== 'Status';
  const flinches = (move.secondaries || []).some(s => s.volatileStatus === 'flinch');
  const flags = {};
  for (const [ours, theirs] of Object.entries(FLAG_MAP)) flags[ours] = Boolean(move.flags[theirs]);
  return { type: move.type, category: move.category, accuracy: move.accuracy === true ? 0 : move.accuracy, pp: move.pp,
    priority: move.priority, ...flags, kingsRock: damaging && !flinches, description: move.shortDesc };
}
function moveEntry(move) {
  if (!RANGES[move.target]) throw new Error(`${move.name}: no range for Showdown's target ${move.target}`);
  const damaging = move.category !== 'Status';
  return { name: move.name, ...moveFields(move), power: damaging && move.basePower === 0 ? 1 : move.basePower, range: RANGES[move.target],
    effect: 'SHOWDOWN', effectChance: move.secondary?.chance ?? 0, metronome: Boolean(move.flags.metronome), mimic: !move.flags.failmimic,
    assist: !move.flags.noassist, sleepTalk: !move.flags.nosleeptalk && !move.flags.charge, hm: false };
}

// ---- what a move does, as Showdown's data has it, to find the closest the game plays ----
const STATS = ['atk', 'def', 'spe', 'spa', 'spd', 'accuracy', 'evasion'];
const boostVector = boosts => STATS.map(s => (boosts && boosts[s]) || 0);
function behaviour(move) {
  const secs = (move.secondaries || []).map(s => ({ status: s.status || '', volatile: s.volatileStatus || '',
    boosts: boostVector(s.boosts).join(','), self: boostVector(s.self?.boosts).join(',') }));
  return {
    status: move.category === 'Status', multihit: JSON.stringify(move.multihit || 1), drain: JSON.stringify(move.drain || 0),
    recoil: JSON.stringify(move.recoil || 0), selfSwitch: Boolean(move.selfSwitch), forceSwitch: Boolean(move.forceSwitch),
    priority: Math.sign(move.priority), crit: move.willCrit ? 'always' : (move.critRatio || 1) > 1 ? 'high' : '',
    heal: JSON.stringify(move.heal || 0), selfBoosts: boostVector(move.self?.boosts).join(','), boosts: boostVector(move.boosts).join(','),
    boostsSelf: move.target === 'self' || move.target === 'adjacentAllyOrSelf' || move.target === 'allySide',
    secs: JSON.stringify(secs), recharge: move.self?.volatileStatus === 'mustrecharge', lockedmove: move.self?.volatileStatus === 'lockedmove',
    volatile: move.volatileStatus || '', side: move.sideCondition || '', weather: move.weather || '', terrain: move.terrain || '',
    charge: Boolean(move.flags.charge), stalling: Boolean(move.stallingMove), selfdestruct: move.selfdestruct || '',
    mindBlown: Boolean(move.mindBlownRecoil), ohko: Boolean(move.ohko), thaws: Boolean(move.thawsTarget || move.flags.defrost),
    status1: move.status || ''
  };
}
const same = (a, b) => JSON.stringify(a) === JSON.stringify(b);
// A short description Showdown gives a move whose whole effect its data says (no code of its own)
const PLAIN = [/^No additional effect\.$/, /^\d+% chance to [^.]+\.$/, /^(Lowers|Raises) the (target|user)'s [^.]+ by \d+\.$/,
  /^Has (\d+\/\d+|\d+%) recoil\.$/, /^User recovers \d+% of the damage dealt\.$/, /^Usually goes first\.$/, /^High critical hit ratio\.$/,
  /^Always results in a critical hit\.$/, /^Hits (2|3|2-5) times in one turn\.$/, /^User switches out after damaging the target\.$/,
  /^100% chance to [^.]+\.$/, /^This move does not check accuracy\.$/, /^Lowers the user's [^.]+ by \d+\.$/, /^Nearly always goes first\.$/,
  /^Hits adjacent (Pokemon|foes)\.( The power is 0\.75x in Doubles\.)?$/, /^No additional effect\. Hits adjacent (Pokemon|foes)\.$/, /^\d+% chance to [^.]+\. Hits adjacent (Pokemon|foes)\.$/,
  /^Lasts 2-3 turns\. Confuses the user afterwards\.$/];
const plain = move => PLAIN.some(re => re.test(move.shortDesc.replace(/Sp\. /g, 'Sp ')));

// Moves whose code does more than Showdown's data says, each the move the game has whose code does the same, and
// whether that's exact; null: nothing close
const BY_HAND = {
  Thunderclap: ['Sucker Punch', true], 'Misty Explosion': ['Explosion', false], 'Burning Jealousy': ['Pound', false], 'Alluring Voice': ['Pound', false], 'Make It Rain': ['Overheat', false], 'Gigaton Hammer': ['Pound', false], 'Blood Moon': ['Pound', false], 'Hard Press': [null],   // (Wring Out's and Crush Grip's power is the game's code for those two moves, not an effect)
   'Dragon Energy': ['Eruption', true],
  'Supercell Slam': ['High Jump Kick', true], Ruination: ['Super Fang', true], Comeuppance: ['Metal Burst', true],
  'Steel Beam': ['Mind Blown', false], Chloroblast: ['Mind Blown', false], 'Triple Axel': ['Triple Kick', false],
  'Raging Bull': ['Brick Break', false], Obstruct: ["King's Shield", false], 'Silk Trap': ["King's Shield", false],
  'Burning Bulwark': ['Spiky Shield', false], Snowscape: ['Hail', false], 'Chilly Reception': ['Hail', false],
  'Mortal Spin': ['Rapid Spin', false], 'Axe Kick': ['High Jump Kick', false], 'Upper Hand': ['Fake Out', false],
  'Psychic Fangs': ['Brick Break', true], 'Lunar Blessing': ['Recover', false], 'Take Heart': ['Calm Mind', false],
  'Life Dew': ['Recover', false], 'Jungle Healing': ['Recover', false], 'Meteor Beam': ['Skull Bash', false],
  'Electro Shot': ['Skull Bash', false], 'Double Shock': ['Burn Up', false], 'Glaive Rush': [null], 'Court Change': [null],
  'Shed Tail': [null], 'Revival Blessing': [null], Doodle: [null], 'Spicy Extract': [null], Decorate: [null], Coaching: [null],
  'Dragon Cheer': [null], 'Fillet Away': [null], 'No Retreat': [null], 'Clangorous Soul': [null], Octolock: [null],
  'Stuff Cheeks': [null], Teatime: [null], 'Magic Powder': [null], 'Corrosive Gas': [null], 'Power Shift': [null],
  'Blazing Torque': [null], 'Wicked Torque': [null], 'Noxious Torque': [null], 'Combat Torque': [null], 'Magical Torque': [null]
};

// New abilities as one the game plays under generation 7's rules (`exact` never: none is the same); NEUTRAL_ABILITY
// (no effect in battle) for the rest
const ABILITIES = {
  Libero: 'Protean', 'Mirror Armor': 'Clear Body', 'Cotton Down': 'Gooey', 'Punk Rock': 'Soundproof', 'Ice Scales': 'Multiscale',
  Ripen: 'Gluttony', 'Ice Face': 'Disguise', 'Steely Spirit': 'Steelworker', 'Wandering Spirit': 'Mummy', 'Gorilla Tactics': 'Hustle',
  'Pastel Veil': 'Immunity', 'Unseen Fist': 'Infiltrator', 'Chilling Neigh': 'Moxie', 'Grim Neigh': 'Beast Boost',
  'As One (Glastrier)': 'Moxie', 'As One (Spectrier)': 'Unnerve', 'Lingering Aroma': 'Mummy', 'Seed Sower': 'Grassy Surge',
  'Thermal Exchange': 'Water Veil', 'Anger Shell': 'Berserk', 'Well-Baked Body': 'Flash Fire', 'Guard Dog': 'Own Tempo',
  'Good as Gold': 'Magic Bounce', 'Orichalcum Pulse': 'Drought', 'Hadron Engine': 'Electric Surge', 'Sharpness': 'Tough Claws',
  'Armor Tail': 'Queenly Majesty', 'Earth Eater': 'Levitate', "Mind's Eye": 'Keen Eye', 'Toxic Chain': 'Poison Touch',
  'Purifying Salt': 'Shield Dust', 'Electromorphosis': 'Static', 'Wind Power': 'Volt Absorb', 'Wind Rider': 'Sap Sipper',
  'Rocky Payload': 'Rock Head', 'Transistor': 'Plus', "Dragon's Maw": 'Steelworker', 'Steam Engine': 'Water Absorb',
  'Sand Spit': 'Sand Stream', 'Mimicry': 'Color Change', 'Quick Draw': 'Quick Feet', 'Curious Medicine': 'Natural Cure',
  'Toxic Debris': 'Poison Point', 'Cud Chew': 'Gluttony', 'Supersweet Syrup': 'Intimidate', 'Hospitality': 'Healer',
  'Embody Aspect (Teal)': 'Speed Boost', 'Embody Aspect (Wellspring)': 'Water Absorb', 'Embody Aspect (Hearthflame)': 'Mold Breaker',
  'Embody Aspect (Cornerstone)': 'Sturdy', 'Piercing Drill': 'Infiltrator', Dragonize: 'Aerilate', 'Mega Sol': 'Drought', 'Spicy Spray': 'Flame Body',
  'Fire Mane': 'Flash Fire', 'Costar': 'Trace', 'Commander': 'Water Veil', 'Opportunist': 'Simple'
};

// The items these Pokémon evolve by that the game hasn't: each the level it evolves at instead
const EVOLUTION_ITEMS = { 'Tart Apple': 35, 'Sweet Apple': 35, 'Syrupy Apple': 35, 'Cracked Pot': 35, 'Unremarkable Teacup': 35,
  'Metal Alloy': 50, 'Auspicious Armor': 40, 'Malicious Armor': 40, 'Galarica Cuff': 37, 'Galarica Wreath': 37 };

async function main() {
  const dex = Dex.forGen(9), dex7 = Dex.forGen(7);
  const gen7 = JSON.parse(fs.readFileSync(path.join(OUT, 'gen7.json'), 'utf8'));
  const colosseum = {};   // every later move's way of playing, generations 4 to 7 (gen<N>-colosseum.json), by name
  for (const n of [4, 6, 7]) Object.assign(colosseum, JSON.parse(fs.readFileSync(path.join(OUT, `gen${n}-colosseum.json`), 'utf8')).moves);
  const gen4 = JSON.parse(fs.readFileSync(path.join(OUT, 'gen4.json'), 'utf8'));

  // ---- moves ----
  const isNew = m => m.exists && m.num >= FIRST_NEW_MOVE && m.num <= LAST_MOVE && !m.isMax && !m.isZ && m.isNonstandard !== 'LGPE' && m.isNonstandard !== 'CAP';
  const newMoves = dex.moves.all().filter(isNew).sort((a, b) => a.num - b.num);
  const moves = {};
  for (const m of newMoves) moves[m.num] = moveEntry(m);

  // the moves the game plays under generation 7's rules, by name: the disc's (the gen 4 file's spelling, the disc's own)
  // and generations 4 to 7's that play as one (not null)
  const candidates = [];
  for (let n = 1; n <= 742; n++) {
    const mv = dex7.moves.all().find(m => m.num === n && !m.isZ && !m.isMax);
    if (!mv) continue;
    if (n < 355) {
      const disc = gen4.moves[n]?.name && (DISC_NAMES[gen4.moves[n].name] || gen4.moves[n].name);
      if (disc) candidates.push({ move: mv, how: { effectAs: disc }, exact: true, disc });
    } else {
      const how = colosseum[mv.name];
      if (!how) continue;
      const play = how.effect !== undefined ? { effect: how.effect } : { effectAs: how.effectAs || how.as };
      candidates.push({ move: mv, how: play, exact: Boolean(how.exact), as: how.as });
    }
  }
  const byName = new Map(candidates.map(c => [c.move.name, c]));
  // its animation: a disc move of the same type and category (and range, where one has it), the nearest in power
  const discMoves = candidates.filter(c => c.disc);
  const animation = m => {
    const pool = discMoves.filter(c => c.move.type === m.type && c.move.category === m.category);
    const ranged = pool.filter(c => c.move.target === m.target);
    const from = (ranged.length ? ranged : pool.length ? pool : discMoves.filter(c => c.move.category === m.category));
    return from.sort((a, b) => Math.abs(a.move.basePower - m.basePower) - Math.abs(b.move.basePower - m.basePower))[0].disc;
  };
  const way = {}, tally = { exact: 0, approximate: 0, out: 0 };
  for (const m of newMoves) {
    let chosen = null, exact = false, note = '';
    const hand = BY_HAND[m.name];
    if (hand) {
      if (hand[0]) { chosen = byName.get(hand[0]); exact = hand[1] && chosen?.exact; note = `as ${hand[0]} (by hand)`; if (!chosen) throw new Error(`${m.name}: no ${hand[0]}`); }
    } else {
      const want = behaviour(m);
      // (a move whose code does more than its data says isn't a match unless it's the same move again: Showdown's
      // generation 7 data has Rapid Spin's later Speed boost, which the game's Rapid Spin hasn't)
      const fits = c => same(behaviour(c.move), want) && (plain(c.move) || c.move.shortDesc === m.shortDesc);
      const match = candidates.find(c => fits(c) && c.exact) || candidates.find(fits);
      if (match) { chosen = match; exact = match.exact && plain(m); note = `as ${match.move.name}${exact ? '' : ' (its effect, not all of this move\'s)'}`; }
      else if (m.category !== 'Status') {
        // a damaging move: the nearest with its added effects, else a hit of its own numbers with none
        const loose = c => { const a = behaviour(c.move), b = { ...want }; return plain(c.move) && a.status === b.status && a.secs === b.secs && a.selfBoosts === b.selfBoosts && a.multihit === b.multihit; };
        chosen = candidates.find(c => loose(c) && c.exact) || candidates.find(c => !behaviour(c.move).status && behaviour(c.move).secs === '[]' && c.move.name === (m.category === 'Physical' ? 'Tackle' : 'Swift'));
        note = `as ${chosen.move.name}: ${loose(chosen) ? 'its added effects' : 'a hit with no added effect'}; not: ${m.shortDesc}`;
      } else {
        // a status move: one changing the same stats the same way, a stage apart at most
        const v = boostVector(m.boosts);
        const near = candidates.filter(c => c.move.category === 'Status' && behaviour(c.move).boostsSelf === behaviour(m).boostsSelf && c.move.boosts)
          .map(c => ({ c, d: boostVector(c.move.boosts).reduce((s, x, i) => s + Math.abs(x - v[i]), 0) })).filter(x => v.some(Boolean) && x.d <= 1)
          .sort((a, b) => a.d - b.d)[0];
        if (near) { chosen = near.c; note = `as ${near.c.move.name}: stat changes a stage apart; not: ${m.shortDesc}`; }
      }
    }
    if (!chosen) { way[m.name] = null; tally.out++; continue; }
    const entry = { as: animation(m), ...chosen.how, exact: Boolean(exact), note };
    if (m.name.length > 12) entry.name = shortMoveName(m.name);
    way[m.name] = entry;
    tally[exact ? 'exact' : 'approximate']++;
  }

  // ---- abilities ----
  const abilities = {};
  for (const a of dex.abilities.all().filter(a => a.num >= 1 && a.num <= LAST_ABILITY && !a.isNonstandard).sort((a, b) => a.num - b.num))
    if (!abilities[a.num]) abilities[a.num] = { name: a.name, description: a.shortDesc };
  // (Showdown numbers the four Ruin abilities 284 to 287, but has Beads of Ruin, Tablets and Vessel at 284: by name)
  const ruin = { 'Tablets of Ruin': 284, 'Sword of Ruin': 285, 'Vessel of Ruin': 286, 'Beads of Ruin': 287 };
  for (const [name, n] of Object.entries(ruin)) abilities[n] = { name, description: dex.abilities.get(name).shortDesc };
  const standIns = {};
  for (const [n, a] of Object.entries(abilities)) if (Number(n) > 233) standIns[a.name] = ABILITIES[a.name] || NEUTRAL_ABILITY;

  // ---- Pokémon ----
  const playable = new Set([...candidates.map(c => c.move.num), ...newMoves.filter(m => way[m.name]).map(m => m.num)]);
  const learnsetOf = async s => {
    let data = await dex.learnsets.get(s.id);
    if (!data?.learnset || !Object.keys(data.learnset).length) data = await dex.learnsets.get(dex.species.get(s.baseSpecies).id);
    const pick = gen => {
      const levels = new Map(), other = {};
      for (const [id, sources] of Object.entries(data?.learnset || {})) {
        const move = dex.moves.get(id);
        if (!move.exists || !playable.has(move.num)) continue;
        for (const source of sources) {
          if (source[0] !== gen) continue;
          if (source[1] === 'L') levels.set(move.num, Math.min(levels.get(move.num) ?? 100, Number(source.slice(2)) || 1));
          else if (KINDS[source[1]]) (other[KINDS[source[1]]] ||= new Set()).add(move.num);
        }
      }
      return { levels, other };
    };
    let got = pick('9');
    if (!got.levels.size) got = pick('8');
    const levelUp = [...got.levels].map(([move, level]) => [level, move]).sort((a, b) => a[0] - b[0] || a[1] - b[1]);
    const sorted = set => [...(set || [])].sort((a, b) => a - b);
    return { levelUp, tm: sorted(got.other.tm), tutor: sorted(got.other.tutor), egg: sorted(got.other.egg) };
  };
  const placeholders = s => {
    const total = Object.values(s.baseStats).reduce((a, b) => a + b, 0);
    return { catchRate: 45, baseExp: Math.round(total / 3), baseFriendship: 50, growthRate: 'mediumSlow', evYield: { hp: 0, attack: 0, defense: 0, speed: 0, spAttack: 0, spDefense: 0 } };
  };
  const wanted = s => s.exists && (!s.isNonstandard || s.isNonstandard === 'Past' || s.isNonstandard === 'Unobtainable');
  const bases = dex.species.all().filter(s => wanted(s) && !s.forme && s.num >= FIRST_NEW_SPECIES && s.num <= LAST_SPECIES).sort((a, b) => a.num - b.num);
  const forms = dex.species.all().filter(s => wanted(s) && s.forme && !s.battleOnly && !s.isMega && !s.isPrimal && !SKIP_FORMS.test(s.forme)
    && (s.num >= FIRST_NEW_SPECIES ? s.num <= LAST_SPECIES : OLD_FORMS.test(s.forme))
    && s.name !== 'Giratina-Origin')   // (generation 4's own form row already: a second would share its name)
    .filter(s => { const b = dex.species.get(s.baseSpecies); return !same([s.types, s.baseStats, s.abilities], [b.types, b.baseStats, b.abilities]); })
    .sort((a, b) => a.num - b.num || a.name.localeCompare(b.name));
  const formNumbers = new Map(forms.map((s, i) => [s.name, FIRST_FORM + FIRST_GEN9_FORM_ROW + i]));
  const numberOf = name => { const s = dex.species.get(name); return s.forme ? formNumbers.get(s.name) || null : s.num; };
  const evolutionsOf = s => (s.evos || []).map(name => dex.species.get(name)).filter(e => e.exists && numberOf(e.name) && (e.num >= FIRST_NEW_SPECIES || formNumbers.has(e.name)))
    .map(e => {
      const into = numberOf(e.name), level = e.evoLevel || 0;
      if (e.evoType === 'useItem' && e.evoItem) return { into, item: e.evoItem === 'Thunder Stone' ? 'Thunderstone' : e.evoItem };
      if (e.evoType === 'levelFriendship') return { into, friendship: true };
      if (e.evoType === 'trade') return e.evoItem ? { into, trade: e.evoItem } : { into, trade: true };
      if (e.evoType === 'levelMove' && e.evoMove) return { into, knowsMove: dex.moves.get(e.evoMove).num };
      if (e.evoType === 'levelHold' && e.evoItem) return { into, heldItem: e.evoItem, time: 'any' };
      return { into, level: level || 36 };
    });
  const species = {};
  const looksOf = name => { name = plainName(name); const n = LOOKS[name] && dex.species.get(LOOKS[name]).num; return n && n <= 807 ? { looksLike: n } : {}; };
  for (const s of bases) {
    const learned = await learnsetOf(s);
    species[s.num] = { name: plainName(s.name), ...(SHORT[plainName(s.name)] ? { gameName: SHORT[plainName(s.name)] } : {}), types: s.types, stats: statsOf(s), abilities: abilitiesOf(s),
      ...(hiddenOf(s) ? { hidden: hiddenOf(s) } : {}), gender: genderOf(s), height: s.heightm, weight: s.weightkg, eggGroups: s.eggGroups,
      evolutions: evolutionsOf(s), ...learned, ...placeholders(s), placeholders: true, ...looksOf(s.name) };
  }
  for (const s of forms) {
    const base = dex.species.get(s.baseSpecies), learned = await learnsetOf(s);
    const formOf = base.num;
    species[formNumbers.get(s.name)] = { name: plainName(s.name), gameName: plainName(base.name), formOf, forme: s.forme, folder: s.forme.toLowerCase(),
      types: s.types, stats: statsOf(s), abilities: abilitiesOf(s), ...(hiddenOf(s) ? { hidden: hiddenOf(s) } : {}),
      gender: genderOf(s), height: s.heightm, weight: s.weightkg, eggGroups: s.eggGroups, evolutions: evolutionsOf(s),
      ...learned, ...placeholders(s), placeholders: true };
  }

  const lastForm = FIRST_FORM + FIRST_GEN9_FORM_ROW + forms.length - 1;
  const version = require('@pkmn/dex/package.json').version;
  const data = {
    generation: 9, name: 'Sword and Shield, Legends: Arceus, Scarlet and Violet', newSpecies: [FIRST_NEW_SPECIES, LAST_SPECIES],
    forms: [FIRST_FORM + FIRST_GEN9_FORM_ROW, lastForm], ownForms: [FIRST_FORM + FIRST_GEN9_FORM_ROW, lastForm],
    newMoves: [FIRST_NEW_MOVE, LAST_MOVE], newAbilities: [77, LAST_ABILITY], speciesOffset: SPECIES_OFFSET_9,
    mechanics: gen7.mechanics,
    sources: [`Pokémon Showdown's data, generation 9 (@pkmn/dex ${version}, MIT)`,
      'catch rate, base experience, EV yield, growth rate and friendship: placeholders (45, base stat total / 3, none, medium slow, 50)'],
    species, moves, abilities
  };
  // (the first seven generations' abilities keep generation 7's file's names and descriptions)
  for (const [n, a] of Object.entries(gen7.abilities)) data.abilities[n] = a;
  fs.writeFileSync(path.join(OUT, 'gen9.json'), `${JSON.stringify(data)}\n`);
  const about = 'How the game plays generations 8 and 9\'s moves and abilities (made by scripts/generation-data/gen9.js, not by hand): '
    + 'each new move plays as the closest move the game has under generation 7\'s rules (`as`: the disc move whose animation it borrows; '
    + '`effect` or `effectAs`: the effect it plays), with its own type, power, accuracy, PP, priority, range and added-effect chance; '
    + '`exact` when that effect is all the move does, null when nothing is close (left out of every learnset); `note` says what. '
    + `abilities: a new ability as one the game plays under generation 7's rules, or ${NEUTRAL_ABILITY} (nothing in battle).`;
  fs.writeFileSync(path.join(OUT, 'gen9-colosseum.json'), `${JSON.stringify({ about, inherits: 7, moves: way, abilities: standIns, evolutionItems: EVOLUTION_ITEMS }, null, 2)}\n`);
  // ---- Legends: Z-A's and Mega Dimension's new Mega Evolutions (Showdown's isNonstandard 'Future'), as data only: the
  // game's Mega Evolution is compiled (host/gen6_megas.h, its stones host/gen6_items.h), so these wait for a build that
  // has them (gen9-megas.json; megas.json's fields, `item` the stone's name, no number yet)
  const known = new Set(JSON.parse(fs.readFileSync(path.join(OUT, 'megas.json'), 'utf8')).forms.map(f => f.showdown));
  const futureAbility = name => { const a = dex.abilities.get(name); return a.num > 233 ? (ABILITIES[name] || null) : name; };
  const newMegas = dex.species.all().filter(x => (x.isMega || /-Mega(-[XYZ])?$/.test(x.name)) && x.num > 0 && x.isNonstandard !== 'CAP' && !known.has(x.name)).sort((a, b) => a.num - b.num || a.name.localeCompare(b.name))
    .map(x => ({ national: x.num, showdown: x.name, name: `Mega ${plainName(x.baseSpecies)}${x.name.startsWith(x.baseSpecies + "-") && !/^(Mega|Mega-[XYZ])$/.test(x.name.slice(x.baseSpecies.length + 1)) ? " (" + x.name.slice(x.baseSpecies.length + 1).replace(/-Mega$/, "") + ")" : ""}${/-Mega-([XYZ])$/.test(x.name) ? ' ' + x.name.slice(-1) : ''}`,
      item: x.requiredItem || null, isNonstandard: x.isNonstandard || null, stats: Object.values(x.baseStats), types: x.types,
      ability: x.abilities[0], ...(futureAbility(x.abilities[0]) !== x.abilities[0] ? { abilityStandIn: futureAbility(x.abilities[0]) } : {}),
      weight: x.weightkg }));
  const stones = [...new Set(newMegas.map(m => m.item).filter(Boolean))].map(name => { const it = dex.items.get(name); return { name, num: it.num, megaStone: it.megaStone, description: it.shortDesc || it.desc }; });
  fs.writeFileSync(path.join(OUT, 'gen9-megas.json'), `${JSON.stringify({ generation: 9, source: `Pokémon Showdown's data (@pkmn/dex ${version}, MIT): its 'Future' Megas, Legends: Z-A's and the Mega Dimension's`,
    about: 'Data only: the game plays Mega Evolution from compiled tables (src/game/host/gen6_megas.h), which these are not in yet. abilityStandIn: null where nothing the game plays is close.',
    forms: newMegas, stones }, null, 1)}\n`);
  console.log(`gen9-megas.json: ${newMegas.length} new Megas, ${stones.length} stones`);
  const outAbilities = Object.values(standIns).filter(v => v === NEUTRAL_ABILITY).length;
  console.log(`gen9.json: ${bases.length} Pokémon, ${forms.length} forms (${forms.map(s => s.name).join(', ')}); `
    + `${newMoves.length} new moves: ${tally.exact} exact, ${tally.approximate} approximate, ${tally.out} left out; `
    + `${Object.keys(standIns).length} new abilities: ${Object.keys(standIns).length - outAbilities} as a similar one, ${outAbilities} as ${NEUTRAL_ABILITY}; @pkmn/dex ${version}`);
}

main().catch(error => { console.error(error); process.exit(1); });
