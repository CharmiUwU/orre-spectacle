'use strict';
// Convert the stock Story editor output into native 11g rows. These edits are
// read on a private card. They must never be imported into a stock launcher.
const fs=require('node:fs'),path=require('node:path'),assert=require('node:assert/strict');
const {models}=require('./models.cjs');
const {makeVersion,openData}=require('../campaign/story.cjs');
const {verify}=require('../campaign/verify.cjs');
const {partnersFor,rematches}=require('../campaign/chapters.cjs');
const {exceptional,signature}=require('../campaign/roster.cjs');
const fixed=(n)=>n<807 ? exceptional(n) : n<810 || (n>=888 && n<=898) || (n>=984 && n!==996 && n!==997 && n!==998);
const lines=f=>fs.readFileSync(f,'utf8').trim().split(/\r?\n/);
const range=(a,b)=>Array.from({length:b-a+1},(_,i)=>i+a);
const number=(tag)=>Number.parseInt(tag,16);

function generate(db,host,kit) {
 const {game,story}=db,xd=game==='xd';
 const base=makeVersion(db);
 verify(db,JSON.stringify(base.out));
 const version=structuredClone(base.out);
 version.name='Shadow Stones • Spectacle';
 const data={...db.data,later:structuredClone(db.data.later)};
 const byKey=new Map(data.trainers.map(t=>[t.key,t]));
 const deck=version.trainers, report=[], shopGuide=[], pool=[];
 const spec=models(path.join(kit,'mods/roster/expansion-mega7-v2-bounds-ash3.bin'));
 const map={m:new Map(),s:new Map(),i:new Map()}, rev={m:new Map(),s:new Map(),i:new Map()};
 const speciesId=id=>xd && id>=413?id+2:id;
 const itemId=id=>xd?id+46:id;
 for(const l of lines(path.join(kit,'mods/roster/names.tsv'))){
  let [kind,name,id]=l.split('\t'); if(!map[kind]) continue;
  id=Number(id);
  if(kind==='m' && !xd && id>=375)id-=17;
  if(kind==='i' && !xd && id>=594)id-=46;
  if(kind==='s'){
    if(id===413 || id===414) id=speciesId(id===413?464:472);
    else if(!xd && id>=415)id-=2;
  }
  map[kind].set(name,id);
  if(!rev[kind].has(id)) rev[kind].set(id,name);
 }
 const later=items=>items.map(([name,id])=>({id,name,available:true}));
 data.later.items=later([...map.i]).filter(i=>i.id>=itemId(0x224));
 data.later.moves.push(...later([...map.m]).filter(m=>m.id>= (xd?375:358)));
 const dex=new Map(), national=new Map(),types=new Map();
 for(const [id,s] of db.rows)if(id<=411){
   national.set(id,s.national);dex.set(s.national,id);
   if(s.row)types.set(id,[s.row[48],s.row[49]]);
 }
 data.later.species=[];
 for(const [row,s] of spec) {
   const id=speciesId(row); national.set(id,s.national);types.set(id,s.types);
   if(!dex.has(s.national))dex.set(s.national,id);
   data.later.species.push({id,name:rev.s.get(id)||String(id),available:true});
 }
 // Stock 0.7.1 reuses XD's Poké Spot indices. 11g keeps the two
 // generation IV species in its expansion and shifts the complete table.
 for (const [k,team] of Object.entries(deck))for(const m of team)if(m?.species){
   const original=db.rows.get(m.species);
   if(xd && [413,414].includes(m.species))m.species=speciesId(m.species===413?464:472);
   assert.equal(national.get(m.species),original?.national,game+' '+k+' species '+m.species);
 }
 const forms=[];
 for(const f of ['gen9_megas.h','gen9_megas2.h']){
   for(const l of lines(path.join(host,f))){
     const match=/^\s*\{ (\d+), (0x[\dA-F]+), (\d+), 0, .*?"MEGA ([^"]+)"/.exec(l);
     if(match)forms.push({n:+match[1],item:itemId(number(match[2])),form:+match[3],title:match[4]});
   }
 }
 const stones=[...new Set(forms.map(f=>f.item))];
 assert.equal(forms.length,49);assert.equal(stones.length,45);
 const classic=range(itemId(0x2a5),itemId(0x2d5)), crystals=range(itemId(0x2d6),itemId(0x2f7));
 for(const id of [...classic,...stones,...crystals])assert(rev.i.has(id),'Missing item '+id);
 function stock(shops,ids,price) {
   for(const key of shops) {
     const shop=data.shops[key];assert(shop && !shop.locked);
     const goods=version.shops[key]=[...new Set([...(version.shops[key]||shop.items),...ids])];
     assert(goods.length<=story.MAX_SHOP_ITEMS);
     shopGuide.push([shop.name,ids.map(i=>rev.i.get(i)).join(', ')]);
     for(const id of ids)version.prices[id]={price,coupons:Math.ceil(price/10)};
   }
 }
 // Keep every original product and the selections across story changes.
 stock(xd?[6,14,15]:[3],crystals.slice(0,18),1800);
 stock(xd?[3,13]:[5],crystals.slice(18),3200);
 stock(xd?[5,12,19]:[6],classic,6000);
 stock(xd?[1]:[7],stones,7000);
 const after=rematches(data), before=new Set([...after.values()].map(m=>m.from));
 const positions=new Map();
 for(const area of data.places)for(const room of area.rooms)for(const card of room.cards)
  for(const stage of card.stages)for(const k of stage.keys)if(!positions.has(k))positions.set(k,[area.name,room.name,card.name].filter(Boolean).join(' / '));
 for(const [k,team] of Object.entries(deck)) {
   const t=byKey.get(k);
   if(after.has(k)||t.sharedWith?.length||team.some(m=>m?.addShadow)||base.report.bosses.some(b=>b.key===k)) continue;
   const authored=partnersFor(game,t);
   for (const [index,m] of team.entries()){
     const orig=t.team[index]; if(!m || !orig || orig.shadow || orig.shared || m.shadow || m.item || orig.item || authored?.has(index)) continue;
     const n=db.rows.get(orig.species).national;
     if(fixed(n)||signature(t,n,index)||orig.species===m.species)continue;
     const storySlot=t.group==='Story';
     if(storySlot && (m.level<19 || !positions.has(k) || (xd && t.index<=30)))continue;
     pool.push({k,t,index,m,storySlot,paired:before.has(k)});
   }
 }
 const used=new Set(),usedRows=new Set(),maxUsers=[],newCatches=[];
 const keyBy=s=>s.t.deck+':'+(xd?s.t.team[s.index].row:s.t.first+s.index);
 function give(kind,n,moveNames,item,desired,opts={}){
   const id=opts.id||dex.get(n);assert.equal(national.get(id),n,'Missing species '+n);
   assert(!fixed(n));
   const weight=s=>{
     const sameType=types.get(s.m.species)?.some(t=>types.get(id)?.includes(t));
     return Math.abs(s.m.level-desired)*5+(s.m.level<desired-7?45:0)+s.index*4+(sameType?0:8)
       +(opts.shadow && s.t.team.some(o=>o?.shadow)?10:0)+(opts.preferred===s.k?-1000:0);
   };
   const matches=pool.filter(s=>s.storySlot===!opts.circuit && !used.has(s.k) && !usedRows.has(keyBy(s))
     && (!opts.shadow || (!s.paired && (xd ? s.t.index<=198 : s.t.index>=40)
        && !/Mt. Battle|Stadium|Colosseum|Pre Gym|Battle CD|Simulation/i.test(positions.get(s.k)))) && !deck[s.k].some((v,i)=>i!==s.index && v && national.get(v.species)===n));
   const s=matches.sort((a,b)=>weight(a)-weight(b))[0];
   if(!s)throw Error('No eligible slot for '+[kind,n,JSON.stringify(opts)]);
   const moves=moveNames.map(m=>typeof m==='number'?db.nationalMove(m):map.m.get(m));
   for(const v of moves)assert(v>0 && v<1024,'Invalid move '+moveNames);
   assert(!item||rev.i.has(item));assert(moves.length===4);
   const make=m=>({...m,species:id,item,ability:0,moves,gender:0});
   const v=deck[s.k][s.index]=make(s.m);
   used.add(s.k);usedRows.add(keyBy(s));
   if(opts.shadow){
     v.addShadow=true;
     if(xd)v.shadowMoves=v.level>=37?[358,370,368,0]:[357,370,0,0];
     newCatches.push(s.k);
   }
   if(kind==='Max')maxUsers.push([id,v.level,moves[0]]);
   if(s.paired)for(const [key,a] of after)if(a.from===s.k){
     const pair=a.slots.find(([i])=>i===s.index);
     assert(pair && deck[key]?.[pair[1]],'Missing linked party '+key);
     const m=deck[key][pair[1]];
     deck[key][pair[1]]=make(m);
     if(kind==='Max')maxUsers.push([id,m.level,moves[0]]);
   }
   report.push({key:s.k,area:positions.get(s.k)||s.t.group,trainer:s.t.name,slot:s.index+1,
     level:v.level,kind,name:rev.s.get(id)||String(n),item:rev.i.get(item)||'',shadow:!!opts.shadow,
     species:id,moves,itemId:item,source:keyBy(s)});
 }
 // Handpicked partners, level bands and four regular moves after purification.
 // Use the native name table for moves beyond the launcher's generation list.
 const builds={
   36:[32,574,60,47,111],71:[33,75,51,79,22],121:[38,352,60,105,129],
   149:[55,337,332,86,401],154:[36,75,115,235,34],160:[36,401,242,8,184],
   227:[38,211,332,28,191],478:[39,196,247,109,114],500:[40,535,280,36,339],
   530:[41,529,232,157,14],545:[40,224,305,228,97],560:[40,242,280,317,184],
   604:[44,85,242,86,53],609:[43,247,53,109,261],652:[42,402,280,596,317],
   655:[43,53,94,261,113],658:[41,594,399,98,104],668:[37,53,304,184,36],
   670:[25,574,75,270,345],687:[36,400,60,95,33],689:[43,534,157,317,110],
   691:[47,188,225,352,92],701:[35,560,332,197,98],780:[48,406,304,86,53],
   870:[35,280,317,29,334],26:[32,85,98,86,104],358:[31,60,281,215,35],
   359:[40,400,332,14,98],398:[39,332,36,98,17],445:[49,337,163,91,184],
   448:[43,396,232,319,98],623:[46,325,222,247,334],678:[32,60,113,115,129],
   740:[39,8,280,317,334],768:[42,404,453,210,334],952:[38,53,75,74,44],
   970:[45,408,188,109,334],978:[41,352,406,150,203],998:[55,337,8,163,184]
 };
 const targets=stones.map(i=>forms.find(m=>m.item===i)).filter(f=>!fixed(f.n));
 assert.equal(targets.length,40);
 // The separate Bond form is obtainable even though a regular Greninja
 // with Greninjite can also be caught. Do not give the Bond form a stone.
 give('Bond',658,[594,399,98,104],0,38,{id:speciesId(887),shadow:true});
 const capacity=story.addedShadowLimit(data)-base.report.bosses.filter(b=>b.shadow==='added').length-1;
 const priority=[658,26,154,160,870,448,359,445,398,36,500,678,952,978,970,998];
 targets.sort((a,b)=>(priority.indexOf(b.n)>=0)-(priority.indexOf(a.n)>=0)||builds[b.n][0]-builds[a.n][0]);
 for(const [i,f] of targets.entries()){
    const [level,...moves]=builds[f.n];
    give('Mega',f.n,moves,f.item,level,{shadow:i<capacity});
 }
 const z=[
   [25,790,344,98,86,104],[133,791,387,98,28,44],[143,792,416,34,156,44],
   [724,795,662,75,332,109],[727,796,663,424,44,184],[730,797,664,196,47,574],
   [784,800,691,337,280,334],[745,801,444,157,98,184],[778,802,583,425,185,104],
   [637,781,483,53,318,16],[523,784,209,98,86,39],[658,782,594,352,98,104],
   [407,783,345,75,78,14],[475,773,280,427,332,14],[715,787,406,403,44,103],
   [553,788,242,222,184,317],[700,789,574,129,98,113],[376,780,309,232,60,334]
 ];
 const max=[
   [815,'PYROBALL',98,24,83],[812,'DRUMBEATING',75,21,103],[818,'SNIPESHOT',352,98,54],
   [834,352,317,44,110],[823,211,332,31,97],[849,85,188,103,48],
   [839,157,53,205,334],[851,424,450,44,103],[858,94,574,113,47],
   [861,242,574,269,185],[841,345,225,74,44],[842,402,225,105,219],
   [869,574,129,105,270],[879,231,222,111,36],[884,430,225,334,163],
   [6,53,332,163,184],[3,75,188,79,74],[9,352,44,110,196],[25,85,86,98,104],
   [12,318,16,79,93],[52,163,44,28,45],[68,280,317,116,69],[94,247,95,188,109],
   [99,152,11,110,23],[131,196,352,47,34],[133,36,98,44,28],[143,34,44,156,173],
   [569,188,124,133,34],[826,60,93,113,115],[844,91,317,137,29],
   [845,352,332,64,54],[887,225,247,98,86],[887,399,406,97,109]
 ];
 const repeat=(rows,kind)=>rows.forEach((r,i)=>{
   const [n,it,...moves]=r;
   give(kind,n,kind==='Max'?[it,...moves]:moves,kind==='Max'?0:itemId(it-46),
        Math.max(21,(db.evo.get(n)||22),[815,812,818].includes(n)?40:26+i%6*4),{circuit:i>= (kind==='Max'?15:10)});
 });
 repeat(z,'Z');
 repeat(max,'Max');
 for(const t of data.trainers){
   const members=deck[t.key];if(!members)continue;
   for(const [i,m] of members.entries()) {
     const orig=t.team[i]; if(!orig)continue;
     if(orig.shadow) {assert.equal(m.shadow,orig.shadow);continue;}
     const n=db.rows.get(orig.species).national;
     if(exceptional(n))assert.equal(m.species,orig.species,'protected '+t.key);
     if(signature(t,n,i))assert.equal(m.species,base.out.trainers[t.key][i].species,'signature '+t.key);
     assert.equal(m.level,orig.level);
   }
 }
 const compiled=story.compileEdits(data,version);
 for(const [what,count] of Object.entries(compiled.skipped))assert.equal(count,0,'Skipped '+what);
 const rows=new Map(), teams=new Map(),shadows=new Set();
 for(const l of compiled.text.split('\n')) {
   const [tag,d,a,b,c]=l.split(' ');
   if(tag==='row')rows.set(d+':'+a,Buffer.from(b,'hex'));
   if(tag==='team')teams.set(d+':'+a+':'+b,Number(c));
   if(tag==='addshadow')shadows.add(d+':'+a+':'+b);
 }
 const handoffs=[...report,...base.report.bosses.map(b=>({...b,shadow:b.shadow==='added'}))];
 for(const r of handoffs){
   const t=byKey.get(r.key),i=r.slot-1,entry=[t.deck,t.index,i].join(':');
   const no=xd?teams.get(entry)??t.team[i]?.row:t.first+i, bytes=rows.get(t.deck+':'+no);
   assert(bytes,'Missing native row '+entry);
   assert.equal(bytes.readUInt16BE(xd?0:10),r.species,entry);
   assert.equal(bytes.readUInt16BE(xd?4:18),r.itemId,entry);
   assert.equal(bytes[xd?2:4],r.level,entry);
   assert.equal(shadows.has(entry),r.shadow,entry);
   if(r.moves)for(let j=0;j<4;j++)assert.equal(bytes.readUInt16BE(xd?20+2*j:54+8*j),r.moves[j],entry);
 }
 assert.equal(shadows.size,story.addedShadowLimit(data));
 for(const id of [...stones,...classic,...crystals]){
   assert(Object.values(version.shops).some(goods=>goods.includes(id)));
   assert(version.prices[id].price>0);
 }
 console.log(game,compiled.changes,'edits, zero skips,',forms.length,'new Mega forms,',shadows.size,'extra Shadows,',newCatches.length,'new catches');
 return {text:compiled.text,plan:{game,report,shopGuide,classic:base.report.bosses,forms,maxUsers},base};
}
// The story climb and the level 50/100 competitions have distinct trainer
// tables. Discover the actual trainer indices in the same order as Orre.
function colosseumVenues(data,plan) {
 const ids=new Map(data.trainers.map(t=>[t.key,t.index]));
 const stages=new Map();
 const set=(key,row)=>{
   assert(ids.has(key) && Number.isInteger(row) && row>=0 && row<53);
   stages.set(ids.get(key),row);
 };
 const tour=range(0,52);
 // Put the water stadium at battle 50 without losing any other venue.
 [tour[13],tour[49]]=[tour[49],tour[13]];
 for(const area of data.places)for(const room of area.rooms){
   const climb=room.name==="Mt. Battle's 100 trainers";
   if(!climb && area.name!=='Battle Mode and the rest')continue;
   const keys=room.cards.flatMap(c=>c.stages.flatMap(s=>s.keys));
   if(climb)assert.equal(keys.length,100);
   keys.forEach((k,i)=>set(k,tour[i%tour.length]));
 }
 assert.equal(new Set(stages.values()).size,53);
 assert.equal(range(218,317).filter(i=>stages.has(i)).length,100);
 const venues=[1,8,10,11,9,12,17,16,14,0,18,19,2,15,13];
 let i=0;
 for(const r of plan.report)if(r.kind==='Max' && !stages.has(ids.get(r.key)))set(r.key,venues[i++%venues.length]);
 // Story bosses, in the same order as the named stone encounters.
 const bosses={t162:40,t196:2,t211:44,t326:41,t378:25,t403:18,t425:15,t437:4,t439:21,t472:46};
 for(const {key} of plan.classic)set(key,bosses[key]);
 return [...stages].sort(([a],[b])=>a-b);
}
module.exports={generate,colosseumVenues};
if(require.main===module){
 const [src,host,kit,out,colo,xd]=process.argv.slice(2);
 for(const iso of [null,xd]){
   const db=openData(src,colo,iso);
   const {text,plan}=generate(db,host,kit);
   if(db.game==='xd'){
     const stadiums=[13,1,8,10,11,9,12,17,16,14,0,18,19,2,15];
     const matches=plan.report.filter(m=>m.kind==='Max' && m.key.startsWith('1:'));
     assert.equal(matches.length,stadiums.length);
     const rows=matches.map((m,i)=>'    {'+Number(m.key.slice(2))+', '+stadiums[i]+'},').join('\n');
     fs.writeFileSync(path.join(out,'venues.h'),'static const unsigned short story_venues[][2] = {\n'+rows+'\n};\n');
   }
   fs.writeFileSync(path.join(out,db.game+'.in'),text);
   const users=plan.maxUsers.map(a=>'    {'+a.join(', ')+'},').join('\n');
   let header='static const unsigned short story_max_users[][3] = {\n'+users+'\n};\n';
   if(db.game==='colosseum'){
     const venues=colosseumVenues(db.data,plan);
     const trainers=new Map(db.data.trainers.map(t=>[t.index,t]));
     plan.venues=venues.map(([id,row])=>[trainers.get(id).key,trainers.get(id).name,row]);
     const rows=venues.map(a=>'    {'+a.join(', ')+'},').join('\n');
     header+='static const unsigned short story_colosseum_venues[][2] = {\n'+rows+'\n};\n';
   }
   fs.writeFileSync(path.join(out,db.game+'.h'),header);
   fs.writeFileSync(path.join(out,db.game+'.plan'),JSON.stringify(plan,null,2)+'\n');
 }
}
