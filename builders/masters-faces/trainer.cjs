// node trainer.cjs LAUNCHER MODEL.glb BATTLE.pkx boy|girl FOLDER: writes the eyes.bin and the lips.bin of a trainer, where there are any, and prints the pose
// for the portraits
const fs = require('node:fs');
const path = require('node:path');
const { eyesTable } = require('./eyes.cjs');
const { lipsTable } = require('./lips/table.cjs');
const { standing } = require('./pose.cjs');

const [launcher, model, battle, body, folder] = process.argv.slice(2);
const from = name => require(path.join(launcher, 'src', name));
const { readGlb } = from('model-import.js'), { colosseumPkx } = from('xd-disc.js'), { parseModel, parseClip } = from('hsd-model.js');
const { decodePng } = from('pokemon-packs.js'), { slotClip } = from('hero-snag.js'), { jointLocal } = from('hero-retarget.js');

const glb = readGlb(fs.readFileSync(model)), file = fs.readFileSync(battle), colosseum = colosseumPkx(file), target = parseModel(colosseum);
const save = (name, data) => { if (data) fs.writeFileSync(path.join(folder, name), data); };
save('eyes.bin', eyesTable(glb, target, body === 'girl', decodePng));
save('lips.bin', lipsTable(glb, target.joints.length));
console.log(JSON.stringify(standing(glb, file, colosseum, target.joints, { slotClip, parseClip, jointLocal })));
