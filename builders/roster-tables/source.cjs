// Read names from the local Colosseum disc, the launcher's data and the pinned dex.
'use strict';
const path = require('node:path');
const fs = require('node:fs');
const [launcher,rom,tables,npm,output] = process.argv.slice(2);
const src = name => require(path.resolve(launcher,'src',name));
const {Dex} = require(path.resolve(npm,'node_modules/@pkmn/dex'));
const id = name => name.normalize('NFKD').replace(/[^a-zA-Z0-9]/g,'').toUpperCase();
const lists = {};
for (const [kind,collection] of Object.entries({s:'species',m:'moves',a:'abilities',i:'items'})) {
  lists[kind]=Dex[collection].all().map(row=>id(row.id));
}
const { Disc }=src('disc');
const poke=src('pokedex');
const disc=new Disc(rom);
try {
  const entry=src('fsys').entries(disc.file('common.fsys')).find(row=>row.name==='common_rel');
  const messages=poke.readMessages(poke.relData(entry.data()),400);
  const dol=poke.readDol(disc);
  const slots=poke.dolOffset(dol,0x803681e8),items=poke.dolOffset(dol,0x80363ce8);
  for(let n=1;n<512;n++) {
    const slot=dol.readUInt16BE(slots+2*n);
    if(!slot)continue;
    const name=messages.get(dol.readUInt32BE(items+40*slot+16));
    if(name)lists.i.push(id(name));
  }
} finally {disc.close()}
for(const num of [4,6,7,9]) {
  const read=name=>JSON.parse(fs.readFileSync(path.join(tables,'generations',name+'.json')));
  const gen=read('gen'+num);
  for(const row of Object.values(gen.species))if(row.name)lists.s.push(id(row.name));
  const itemFile=path.join(tables,'generations','gen'+num+'-items.json');
  if(fs.existsSync(itemFile))for(const row of read('gen'+num+'-items').items)if(row.name)lists.i.push(id(row.name));
}
for(const row of Dex.species.all()) {
  if(!row.forme || !row.baseSpecies)continue;
  const base=id(row.baseSpecies), form=id(row.forme);
  lists.s.push(form+base);
  if(form.startsWith('MEGA'))lists.s.push('MEGA'+base+form.slice(4));
  if(form==='PRIMAL')lists.s.push('PRIMAL'+base);
  const title={ALOLA:'ALOLAN',GALAR:'GALARIAN',HISUI:'HISUIAN',PALDEA:'PALDEAN'}[form];
  if(title)lists.s.push(title+base);
}
for(const key of Object.keys(lists))lists[key]=Array.from(new Set(lists[key]));
fs.writeFileSync(output,JSON.stringify(lists));
