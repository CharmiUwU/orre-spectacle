// Use Orre's own model, face, body and PC-box encoders.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const [launcher, rom, models, out] = process.argv.slice(2);
const packs = require(path.join(launcher, 'src/pokemon-packs.js'));
const names = require('./names.json');
const targets = require('../gmax-models/targets.json');
const rows = [];
for (const [number, name] of Object.entries(names)) {
  const national = Number(number);
  if (national === 890) continue;
  const id = national === 809 ? 1173 : national === 569 ? 595 : national >= 812 ? national+80 : national;
  rows.push({name, national, id});
  const file = path.join(models, 'forms-b', number, 'forms', 'forms.json');
  const list = targets.filter(t => t.national === national).map((t, i) => ({
    folder:path.basename(t.sub), name:'Gigantamax '+name+(i?' (Rapid Strike)':''),
    form:112+i, female:false, kind:'gigantamax'
  }));
  fs.writeFileSync(file, JSON.stringify(list), {flag:'wx'});
}
const tables = packs.readGameTables(rom);
const looks = packs.formModels(tables, path.join(models,'forms-b'), rows, {female3ds:()=>false});
const forms = looks.filter(l=>l.kind==='gigantamax').sort((a,b)=>a.id-b.id||a.form-b.form);
assert.equal(forms.length,33);
for (const each of forms) {
  assert(each.face && each.body && each.model && each.modelShiny);
  // Two long names inherit their base-row label in the 11g overlay.
  each.displayName=[823,851].includes(each.national) ? '' : 'GIGANTAMAX '+names[each.national].toUpperCase()+(each.form===113?' (RAPID STRIKE)':'');
}
// Low Key uses the same rig as Amped. Rapid Strike has its own launcher row.
forms.push({...forms.find(l=>l.national===849),id:1148});
forms.push({...forms.find(l=>l.form===113),id:1150,form:112});
const data=packs.compile({pokemon:[], moves:[], rules:null, ownRows:[],looks:[],types:null,
                          speciesChanges:[],forms});
const chunks=[];
for(let j=0,p=16;j<data.readUInt32BE(8);j++) {
  const end=p+8+((data.readUInt32BE(p+4)+3)&~3);
  if (['FFAC','FBOX','FORM'].includes(data.toString('ascii',p,p+4))) {
    assert.equal(data.readUInt32BE(p+8),35);
    chunks.push(data.subarray(p,end));
  }
  p=end;
}
assert.equal(chunks.length,3);
const header=Buffer.from(data.subarray(0,16));
header.writeUInt32BE(3,8);
fs.writeFileSync(out,Buffer.concat([header,...chunks]),{flag:'wx'});
