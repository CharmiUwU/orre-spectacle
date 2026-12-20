'use strict';

const assert=require('node:assert/strict');
const {makeVersion}=require('./story.cjs');
const {verify}=require('./verify.cjs');

function test(db,text) {
  const {out,report}=makeVersion(db);
  assert.equal(JSON.stringify(out),text.trim(),'The two builds differ');
  const reject=fn=>{const copy=JSON.parse(text);fn(copy);assert.throws(()=>verify(db,JSON.stringify(copy)));};
  const b=report.bosses[0];
  const first=v=>v.trainers[b.key][b.slot-1];
  reject(v=>v.game=db.game==='xd'?'colosseum':'xd');
  reject(v=>first(v).item=0);
  reject(v=>delete first(v).addShadow);
  reject(v=>first(v).level++);
  reject(v=>delete v.trainers[b.key]);
  if (db.game==='xd') reject(v=>v.shadows[18].item=0);
  const xd=db.game==='xd';
  const [firstKey,secondKey,slot]=xd ? ['1:34','1:40',0] : ['t15','t782',0];
  assert.equal(out.trainers[firstKey][slot].species,out.trainers[secondKey][slot].species);
  reject(v=>v.trainers[secondKey][slot].species=xd?db.dex.get(399).id:db.dex.get(396).id);
  const later=db.data.later;
  try {
    db.data.later={...later,shadows:{ok:false,pool:0}};
    assert.throws(()=>verify(db,text),'Missing Shadow support should stop the build');
  } finally {db.data.later=later;}
  console.log('Repeat build matched. Wrong game, missing items, invalid encounters and disabled Shadow support rejected.');
}
module.exports={test};
