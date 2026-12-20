'use strict';
const assert=require('node:assert/strict');

// Use encounter order, including the postgame. The two original Shadow
// holders keep their disc identities. The other entries use extra slots.
const route={
 colosseum:[
  ['t162','Pyrite Cave','The four dancers have company. Keep a second ball for Sudowoodo.'],
  ['t196','Agate Village','Hitmontop is still a snag target. Plan for two Shadows in this fight.'],
  ['t211','Mt. Battle','Watch for Ground attacks. Gliscor can fly right over them.'],
  ['t326','The Under','Pack status cures before taking on Meowstic and Lilligant.'],
  ['t403','Shadow Pokémon Lab','Rotom can ignore Ground attacks. Bring another answer to Electric types.'],
  ['t425','Realgam Tower lobby','Skarmory is still a snag target. Watch for Malamar and Pangoro beside it.'],
  ['t437','Tower Colosseum','Use single-target moves so you can weaken the two Shadows separately.'],
  ['t439','Tower Colosseum','Plan for sand damage before you leave a target at low HP.'],
  ['t378','Deep Colosseum','Keep a ball for Shuckle too. Bring a move that can hit Shedinja.'],
  ['t472','Outskirt Stand','The level gap is enormous. Be especially careful around Togetic.']
 ],
 xd:[
  ['1:61','Cipher Lab','Delcatty is still a snag target. Bring enough balls for both Shadows.'],
  ['1:87','Pyrite Town','Check the held item on the original Shadow catch.'],
  ['1:104','Phenac City','Keep a ball for Lunatone too. Normal and Fighting moves pass through the new Shadow.'],
  ['1:134','Outskirt Stand','Look past the dancers. The new Shadow can be snagged alongside Nosepass.'],
  ['1:165','Cipher Key Lair','Bring enough balls for three Shadows. Watch for Gurdurr and Cubchoo.'],
  ['1:173','Citadark Isle','The flower partner from the lab has evolved. Save balls for Farfetch’d and Altaria too.'],
  ['1:191','Citadark Isle','Save a ball for each of the three Shadows. Avoid sweeping both targets at once.'],
  ['1:193','Citadark Isle','There are four Shadows here. Watch for Clawitzer while you weaken them.'],
  ['1:194','Citadark Isle','Gurdurr and Cubchoo return in their evolved forms. Keep your snag supplies up.'],
  ['1:196','Citadark Isle','Four original Shadows await. Check their held items after the fight.'],
  ['1:221','Gateon Port','Bring a spare ball to the final dance. Dragonite is still here too.']
 ]
};
const escape=s=>String(s).replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;').replaceAll('"','&quot;');
function fieldGuide(report) {
  const path=route[report.game],isXD=report.game==='xd',title=isXD?'Pokémon XD':'Pokémon Colosseum';
  const bosses=new Map(report.bosses.map(b=>[b.key,b]));
  assert.equal(path.length,bosses.size);
  const entries=path.map(([id,area,hint],i)=>{
    const b=bosses.get(id);
    assert(b && bosses.delete(id),'Unknown encounter '+id);
    return `<details><summary><span>${String(i+1).padStart(2,'0')}</span>${escape(area)}</summary>
    <section><small>${escape(b.trainer)} · PARTY SLOT ${b.slot}</small>
    <h2>${escape(b.pokemon)} <i>Lv. ${b.level}</i></h2>
    <strong>◆ ${escape(b.item)}</strong> <em>${b.shadow==='added'?'Additional Shadow':'Original Shadow'}</em>
    <p>${escape(hint)}</p></section></details>`;
  });
  assert.equal(bosses.size,0);
  return `<!doctype html>
<html lang="en"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1">
<title>Shadow Stones · ${title}</title>
<style>
*{box-sizing:border-box}html{background:#120e21;color:#f7f4ff;font:17px/1.56 system-ui,sans-serif;--glow:${isXD?'#97ecf5':'#ffbe82'}}
body{margin:0 auto;max-width:830px;padding:clamp(16px,5vw,48px)}img{width:100%;display:block;margin-bottom:32px}
h1,h2,summary{font-weight:760;line-height:1.2;letter-spacing:-.025em}h1{font-size:clamp(28px,6vw,46px);margin:.2em 0 .4em}
h2{font-size:30px;margin:.3em 0}i,em,footer{font-style:normal;font-size:.93rem;color:#c6bdda}small,summary span{font-size:.8rem;letter-spacing:.11em;font-weight:bold}
small,summary span,strong{color:var(--glow)}small{text-transform:uppercase}em{margin-left:12px}p{margin:.5em 0 1.2em;color:#ddd6ef}
details{border-top:1px solid #46385f}details:last-of-type{border-bottom:1px solid #46385f}summary{padding:19px 6px;cursor:pointer;font-size:1.24rem}
summary span{margin:0 19px 0 10px;font-variant-numeric:tabular-nums}summary:hover,details[open] summary{color:var(--glow)}
section{padding:4px 18px 14px 61px}section p{margin-top:12px}footer{margin-top:24px}
@media(max-width:500px){section{padding-left:10px}em{display:block;margin-left:0}}
</style>
<img src="shadow-stones.svg" alt="Shadow Stones"><small>Snag guide · ${path.length} encounters</small>
<h1>${title}</h1>
<p>Open a location to reveal the trainer, target and stone. Party slots refer to the Story editor. Trainers can send out their Pokémon in a different order. Save before each fight. Snag the Shadow even if it has yet to Mega Evolve. ${isXD?'Win the battle to receive your snag. ':''}The stone stays with the base Pokémon.</p>
${entries.join('\n')}
<footer>Keep your save paired with this version. A missed extra Shadow may have no repeat encounter. This guide runs offline and never reads your save.</footer></html>\n`;
}
module.exports={fieldGuide};
