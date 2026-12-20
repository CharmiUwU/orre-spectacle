'use strict';

const { strict: assert } = require('node:assert');
const path = require('node:path');
const { bosses, aceMoves, shadowMoves, exceptional, signature, protectedTeams } = require('./roster.cjs');
const {rematches,partnersFor} = require('./chapters.cjs');
const total = r => Array.from({length:6}, (_,k) => r.readUInt16BE(0x84+2*k)).reduce((a,b) => a+b);
const roll = text => {
  let seed = 13;
  for (const c of text) seed = (Math.imul(seed, 31) + c.charCodeAt(0)) >>> 0;
  return seed;
};
const nameOf = n => n.toLowerCase().replace(/(^|[- ])\w/g, x=>x.toUpperCase());
const pad = moves => Array.from({length:4}, (_,i) => moves[i] || 0);
const modern = {battleRules:7, generationPokemon:[4,6,7], fairyType:true};

function openData(src, colo, xd) {
  const get = file => require(path.join(src, file));
  const story = get('story-edits'), packs = get('pokemon-packs');
  const trade = get('trade-convert'), generations = get('generations');
  const data = story.readStoryData(xd || colo);
  const game = data.game;
  assert.equal(game, xd ? 'xd' : 'colosseum');
  const tables = packs.readGameTables(colo);
  const built = generations.build(tables, modern);
  const later = packs.generationPokemon(tables, built, {listing:true});
  assert.equal(later.problems.length, 0, 'Unable to load the later generations');
  const itemId = x => trade.itemFromColosseum(game, x);
  const moveId = x => trade.moveFromColosseum(game, x);
  const nationalMove = n => n <= 354 ? n : moveId(built.moves.find(x=>x.number===n).id);
  const laterMoves = built.moves.map(m=>({id:moveId(m.id),name:m.name,available:true}));
  const moves = new Map();
  for (const m of data.moves) if (!m.shadow) moves.set(m.id, {...m, num:m.id, row:tables.moveRows[m.id]});
  for (const m of built.moves) moves.set(moveId(m.id), {...m, num:m.number, id:moveId(m.id)});
  for (const m of moves.values()) {
    m.type=m.row[2];
    m.power=m.row.readInt16BE(0x16);
  }
  const stones = get('generations/gen6-items.json').items.filter(x=>x.megaStone)
    .map(x=>({...x,id:itemId(x.id),available:true}));
  const forms = get('generations/megas.json').forms;
  const original = new Map(tables.species.map(s=>[s.national, s.row]));
  const rows = new Map(data.species.map(s=>[s.id,{...s,row:original.get(s.national)}]));
  const extras = [];
  for (const s of later.pokemon) {
    // Match Orre 0.7.1 storyLaterLists, including XD's two native Gen IV rows.
    const id = game==='colosseum' ? s.id : s.id===464 ? 413 : s.id===472 ? 414 : s.id>=413 ? s.id+2 : s.id;
    if (rows.has(id)) continue;
    const entry = {id, national:s.national, name:nameOf(s.name), available:true,
      row:s.row, learnset:story.learnset(s.row,0xba).map(([level,m])=>[level,moveId(m)])};
    extras.push(entry);
    rows.set(id,entry);
  }
  data.later={species:extras,items:stones,moves:laterMoves,shadows:{ok:true,pool:story.ADDED_SHADOWS[game]},partial:false};
  const dex = new Map();
  for (const row of rows.values()) if (row.row && !dex.has(row.national)) {
    row.bst = total(row.row);
    row.types = [...new Set([row.row[48],row.row[49]])];
    dex.set(row.national,row);
  }
  const evo = new Map();
  for (const s of built.species) for (const e of s.spec.evolutions||[]) {
    const n = Number(String(e.into).split(':').pop());
    if (n && e.level) evo.set(n,Math.min(e.level,evo.get(n)||100));
  }
  const pool = [...dex.values()].filter(s=>s.national>386 && !exceptional(s.national)
    && s.row[1]>0 && s.learnset.length && s.types.length && s.bst>=150 && s.bst<=600);
  assert(pool.length>300);
  return {data,game,story,dex,rows,moves,stones,itemId,forms,nationalMove,pool,evo};
}

// Prefer level-up moves. Rank damaging options and choose a second type when
// possible. Avoid self-KOs, forced switches, team-wide damage and charge traps.
const risky = new Set([18,46,49,68,69,82,90,101,117,120,138,143,153,165,175,179,194,
  199,206,222,243,248,252,262,264,283,329,353,361,363,368,374,376,389,462,486,
  515,535,562,566,576,588,597,620,621,660,683,689,704,707,711,720,12,32,89,57]);
function attacks(s, level, moves) {
  const cap=level<=12 ? 60 : level<=21 ? 75 : level<=30 ? 90 : level<=42 ? 105 : 125;
  const eligible = [...new Set(s.learnset.filter(([l])=>l<=level).map(([,id])=>id))]
    .map(id=>moves.get(id)).filter(m=>m && !risky.has(m.num) && m.power<=cap && m.row[1]>0);
  const damage = eligible.filter(m=>m.power>=20 && m.row[3]!==1);
  const grade = m => m.power * (s.types.includes(m.type)?1.45:1) * ((m.row[4]||100)/100);
  damage.sort((a,b)=>grade(b)-grade(a));
  if (!damage.length) return null;
  const picked = [damage[0]];
  function add(m){if(m && !picked.includes(m) && picked.length<4) picked.push(m);}
  add(damage.find(m=>m.type!==damage[0].type));
  const status = eligible.filter(m=>!m.power && ![100,150,160,166,174,195,216,218,226,271,274,289,415,461,505,516,578].includes(m.num)).reverse();
  add(status[0]);
  for (const m of damage) add(m);
  for (const m of status) add(m);
  if (picked.length < (level>=20 ? 3 : 1)) return null;
  return pad(picked.map(m=>m.id));
}

function makeVersion(db) {
  const {data,game,dex,rows,story,pool,evo,moves,forms,stones,itemId,nationalMove} = db;
  const version={name:'Orre • Shadow Stones 2',trainers:{},shadows:{},shops:{},prices:{}};
  const report={game,teams:0,edited:0,slots:0,laterSpecies:[],protected:[],bosses:[],groups:{}};
  // A species-specific held item is a reason to keep its original owner.
  const keepItem = new Set(data.items.filter(it=>[
    'Light Ball','Metal Powder','Thick Club','Deepseatooth','Deepseascale','Soul Dew','Lucky Punch','Stick'
  ].includes(it.name)).map(it=>it.id));
  const planned=new Map(bosses[game].map(b=>[b[0],b]));
  const links=rematches(data);
  const byKey=new Map(data.trainers.map(t=>[t.key,t]));
  const repeatLevel=new Map();
  for (const [key,{from,slots}] of links) for(const [i,j] of slots) {
    repeatLevel.set(from+'/'+i, byKey.get(key).team[j].level);
  }
  report.pairs=links.size;
  const use=new Map(), cached=new Map(), shared=new Map();
  function laterAt(level) {
    if (!cached.has(level)) {
      const list=[];
      for (const s of pool) {
        if (level < (evo.get(s.national)||1) || (level<16 && s.bst>390) ||
            (level<24 && s.bst>465) || (level<32 && s.bst>530)) continue;
        const set=attacks(s,level,moves);
        if (set) list.push({s,set});
      }
      cached.set(level,list);
    }
    return cached.get(level);
  }
  function update(t,team) {
    version.trainers[t.key]=team;
    report.edited++;
    report.groups[t.group].edited++;
  }
  for (const t of data.trainers) {
    if (t.group==='Unused') continue;
    report.teams++;
    const group=report.groups[t.group] ||= {teams:0,edited:0};
    group.teams++;
    const skip = reason => report.protected.push({key:t.key,trainer:t.name,reason});
    if (protectedTeams[game].has(t.key)) {skip('scripted encounter');continue;}
    // Colosseum sometimes addresses the same six rows from many battles.
    if (game==='colosseum' && shared.has(t.first)) {update(t,shared.get(t.first));continue;}
    let team = t.team.map(m=>m?.shadow ? {shadow:m.shadow} : m && {...m});
    const boss=planned.get(t.key);
    let locked=-1;
    if (boss) {
      const [,name,slot,expected,n,addLevel]=boss;
      locked=slot-1;
      const orig=t.team[locked], species=dex.get(n);
      assert(t.name===name && story.takesAddedShadow(t,data) && !t.sharedWith?.length, 'Unexpected encounter '+t.key);
      assert.equal(orig ? rows.get(orig.species).national : 0,expected,t.key);
      assert(!orig?.item && !exceptional(n) && team.slice(0,locked).every(Boolean),t.key);
      const form=forms.find(f=>f.national===n && f.item && !f.primal);
      const stone=stones.find(it=>it.megaStone===n && it.id===itemId(form.item));
      assert(stone, 'No stone for '+n);
      const level=orig?.level||addLevel;
      if (orig?.shadow) {
        const base=data.shadows[orig.shadow];
        assert(!base.fixed && base.member.species===species.id && !base.member.item);
        version.shadows[orig.shadow]={...base.member,item:stone.id};
      } else {
        const mon={species:species.id,level,item:stone.id,moves:aceMoves[n].map(nationalMove),
          nature:null,gender:null,ability:0,ivs:null,evs:[0,0,0,0,0,0],addShadow:true};
        if (game==='xd') mon.shadowMoves=pad(shadowMoves[n]);
        team[locked]=mon;
      }
      report.bosses.push({key:t.key,trainer:t.name,slot,level,pokemon:species.name,
        species:species.id,item:stone.name,itemId:stone.id,shadow:orig?.shadow||'added'});
    }
    const ids = new Set(t.team.filter(Boolean).map(m=>rows.get(m.species).national));
    if (boss) ids.add(boss[4]);
    const partner=partnersFor(game,t), link=links.get(t.key)?.slots.length ? links.get(t.key) : null;
    // Carry non-Shadow partners across both variants of the same encounter.
    // Keep the alternate's own levels, items and IVs. An extra Shadow never
    // grants a second stone when the game picks the already-snagged version.
    const fixed=new Map(partner||[]);
    if (link) {
      const original=byKey.get(link.from), before=version.trainers[link.from];
      assert(original && before, 'Missing first battle for '+t.key);
      for(const [i,j] of link.slots) {
        const who=before[i];
        if(who.addShadow || who.species===original.team[i].species) fixed.set(j,0);
        else fixed.set(j,rows.get(who.species).national);
      }
    }
    const candidates=[];
    for (const [i,m] of t.team.entries()) {
      if (!m || m.shadow || i===locked || keepItem.has(m.item)) continue;
      const s=rows.get(m.species);
      if (exceptional(s.national) || signature(t,s.national,i)) continue;
      if ((partner && !fixed.has(i)) || fixed.get(i)===0) continue;
      candidates.push({i,m,s});
    }
    const priority=x=>fixed.has(x.i) ? -2 : x.m.item===65535 ? -1 : roll(t.key+'-'+x.i);
    candidates.sort((a,b)=>priority(a)-priority(b));
    let changed=0;
    const requested=[...fixed.values()].filter(Boolean);
    const limit=partner||link ? Math.max(1,requested.length) : Math.ceil(candidates.length/2);
    for (const {i,m,s:old} of candidates) {
      if (changed>=limit) break;
      let choice, score=Infinity;
      for (const c of laterAt(m.level)) {
        const s=c.s;
        if (ids.has(s.national) || (fixed.has(i) && s.national!==fixed.get(i))) continue;
        const next=repeatLevel.get(t.key+'/'+i);
        if (next && next!==m.level && !laterAt(next).some(p=>p.s.id===s.id)) continue;
        const distance=s.bst-old.bst;
        const value=Math.abs(distance) + Math.max(0,distance-20)*2 +
          (s.types.some(type=>old.types.includes(type))?0:55) +
          (use.get(s.id)||0)*16 + roll(game+' '+t.key+' '+i+' '+s.id)%31;
        if (value<score) {score=value;choice=c;}
      }
      assert(choice, 'No suitable replacement at '+t.key);
      const {s,set}=choice;
      ids.add(s.national);
      use.set(s.id,(use.get(s.id)||0)+1);
      const sex=s.row[2];
      team[i]={species:s.id,level:m.level,moves:set,item:m.item===65535 ? 0 : m.item,ability:0,
        nature:m.nature,gender:sex===255?2:sex===254?1:sex===0?0:m.gender===1?1:0,
        ivs:m.ivs,evs:m.evs};
      changed++;
      report.slots++;
    }
    for(const [at,n] of fixed) if(n) assert.equal(rows.get(team[at].species).national,n,'Partner at '+t.key);
    if (changed || boss) {
      update(t,team);
      if (game==='colosseum') shared.set(t.first,team);
    } else skip('protected lineup');
  }
  assert.equal(report.bosses.length,planned.size);
  report.laterSpecies=[...use.keys()].map(id=>rows.get(id).name).sort();
  const normalized=story.normalizeVersion(version,data);
  const out=story.exportVersion(normalized,game);
  delete out.exported; // Optional timestamp. Keep the same output for identical inputs.
  return {out,report};
}
module.exports={openData,makeVersion,attacks};
