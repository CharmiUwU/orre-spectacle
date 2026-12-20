'use strict';

const assert = require('node:assert/strict');
const {chapters,partnersFor,rematches}=require('./chapters.cjs');
const { bosses, protectedTeams, exceptional, signature, aceMoves, shadowMoves } = require('./roster.cjs');

// Test the same JSON the player imports, including the rows the game actually reads.
function verify(db, text) {
  const {data,game,story,rows,forms,stones,itemId,moves,nationalMove} = db;
  const xd = game==='xd';
  const version = story.importVersion(text,data);
  const raw = JSON.parse(text);
  for (const key of ['trainers','shadows','shops','prices']) assert.deepEqual(raw[key],version[key],key+' changed on import');
  assert.deepEqual(version.shops,{});
  assert.deepEqual(version.prices,{});
  assert.deepEqual(Object.keys(version.shadows),xd ? ['18','70'] : []);
  assert.equal(Object.keys(data.shadows).length,xd ? 83 : 48);
  const compiled=story.compileEdits(data,version);
  for (const [key,n] of Object.entries(compiled.skipped)) assert.equal(n,0,'Skipped '+key);
  const binary=new Map(),team=new Map(),added=new Map(),dark=new Map();
  for (const line of compiled.text.trim().split('\n')) {
    const [kind,d,r,...values]=line.split(' ');
    const k=d+':'+r;
    if (kind==='row') {
      assert(!binary.has(k));
      binary.set(k,Buffer.from(values[0],'hex'));
    } else if (kind==='team') team.set(k+':'+values[0],Number(values[1]));
    else if (kind==='addshadow') added.set(k+':'+values[0],values.slice(1).map(Number));
    else if (kind==='dark') dark.set(Number(d),[r,...values].map(Number));
    else assert(['#','storyedits'].includes(kind),'Unexpected edit '+kind);
  }
  const encounters=new Map(bosses[game].map(b=>[b[0],b]));
  const fixtures=[], expectedRows=new Set(), later=new Set();
  const keep=xd ? ['1:1','1:3','1:5','1:7','1:9','1:10','1:15','1:17','1:28','1:72','1:199','1:200','1:222','6:66'] : ['t779','t780','t793'];
  const checkFields=(a,b,fields,key)=>{for (const f of fields) assert.deepEqual(a[f],b[f],key+' '+f);};
  const original=['species','level','gender','nature','ivs','evs','ability','moves'];
  for (const t of data.trainers) {
    const slots=version.trainers[t.key];
    if (t.group==='Unused' || protectedTeams[game].has(t.key) || keep.includes(t.key)) {
      assert(!slots,t.key+' is protected');
      continue;
    }
    assert(slots && slots.length===6,t.key+' missing');
    const plan=encounters.get(t.key);
    let changed=0;
    for (const [i,m] of slots.entries()) {
      const base=t.team[i], key=[t.deck,t.index,i].join(':');
      const boss=plan && plan[2]===i+1;
      if (base?.shadow) assert.deepEqual(m,{shadow:base.shadow},'Changed Shadow '+key);
      if (!boss && (base?.shadow || !base)) {
        if (!base) assert(!m,key);
        continue;
      }
      assert(m,key);
      let value=m, row=xd ? team.get(key) ?? base?.row : t.first+i;
      if (boss) {
        const n=plan[4];
        const form=forms.find(f=>f.national===n && f.item && !f.primal);
        const item=stones.find(s=>s.id===itemId(form.item) && s.megaStone===n);
        assert(item);
        if (base?.shadow) {
          const shadow=data.shadows[base.shadow];
          value=version.shadows[base.shadow];
          row=shadow.rows[0];
          checkFields(value,shadow.member,[...original,'shadowMoves'],key);
          assert.deepEqual(dark.get(base.shadow),[value.level,...value.shadowMoves]);
        } else {
          assert(value.addShadow,key);
          assert.deepEqual(value.moves,aceMoves[n].map(nationalMove),key);
          const shadowSet=(xd ? shadowMoves[n] : []).concat([0,0,0,0]).slice(0,4);
          assert.deepEqual(added.get(key),[value.level,...shadowSet],key);
        }
        assert.equal(rows.get(value.species).national,n,key);
        assert.equal(value.level,base?.level || plan[5],key);
        assert.equal(value.item,item.id,key+' missing Mega Stone');
        fixtures.push([t.deck,t.index,i,row,value.species,value.level,n,item.id,base?.shadow||0]);
      } else {
        assert(!m.addShadow);
        assert.equal(m.level,base.level,key);
        assert.equal(m.item,base.item===65535 ? 0 : base.item,key+' item');
        if (m.species===base.species) {
          checkFields(m,base,original,key);
          continue;
        }
        const before=rows.get(base.species).national, after=rows.get(m.species).national;
        assert(!exceptional(before) && !signature(t,before,i),key+' protected');
        assert(!exceptional(after) && after>386,key+' replacement');
        assert(m.moves.some(id=>moves.get(id)?.power>0),key+' needs an attack');
        later.add(after);
      }
      const index=t.deck+':'+row;
      expectedRows.add(index);
      const b=binary.get(index);
      assert(b && b.length===(xd ? 32 : 80),'Missing compiled row '+index);
      assert.equal(b.readUInt16BE(xd ? 0 : 10),value.species,key);
      assert.equal(b.readUInt16BE(xd ? 4 : 18),value.item,key);
      assert.equal(b[xd ? 2 : 4],value.level,key);
      for(let j=0;j<4;j++) assert.equal(b.readUInt16BE(xd ? 20+j*2 : 54+j*8),value.moves[j],key);
      changed++;
    }
    assert(changed,t.key+' unchanged');
  }
  // Verify the roster seen by both routes through each story event. Compare
  // species, not slots: the game can close up a gap after a successful snag.
  const byKey=new Map(data.trainers.map(t=>[t.key,t]));
  const actual=(key,i)=>(version.trainers[key]||byKey.get(key).team)[i];
  const links=rematches(data);
  assert.equal(links.size,xd?15:96);
  for (const [to,{from,slots}] of links) for(const [i,j] of slots){
    const a=actual(from,i),b=actual(to,j);
    assert.equal(b.species,a.species,from+' → '+to+' partner changed after snag');
    assert(!b.addShadow && !b.shadow,to+' repeated Shadow');
    if (a.addShadow) assert(!stones.some(s=>s.id===b.item),to+' duplicated stone');
  }
  for(const key of Object.keys(chapters[game])){
    const t=byKey.get(key);
    for(const [i,national] of partnersFor(game,t)){
      const mon=actual(key,i);
      assert.equal(rows.get(mon.species).national,national,key+' wrong partner');
      assert(mon.level>=(db.evo.get(national)||1),key+' evolves too soon');
      assert(mon.moves.filter(Boolean).every(m=>rows.get(mon.species).learnset
        .some(([level,id])=>level<=mon.level && m===id)),key+' move above partner level');
    }
  }
  assert.equal(binary.size,expectedRows.size);
  assert.equal(added.size,xd ? 9 : 10);
  assert.equal(dark.size,xd ? 2 : 0);
  assert.equal(fixtures.length,encounters.size);
  assert.equal(Object.keys(version.trainers).length,xd ? 386 : 785);
  assert(later.size>=300);
  return {compiled,fixtures};
}
module.exports={verify};
