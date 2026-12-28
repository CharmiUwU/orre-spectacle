'use strict';
// One trainer: node trainer.cjs MODEL.glb boy|girl FOLDER writes battle.pkx, dance.bin, fingers.bin and, where a skirt or coat is laid over the legs,
// cloth.bin.
const fs = require('node:fs');
const path = require('node:path');
const { script, hero } = require('./kit.cjs');
const { convert } = script('model-import'), { decodePng } = script('pokemon-packs'), { parseModel } = script('hsd-model'),
  { colosseumPkx } = script('xd-disc'), { asDrawn } = script('imported-hero');
const { modelOf } = require('./model.cjs');
const { Hero, fit } = require('./hero.cjs');
const { battleFile } = require('./battle.cjs');
const { danceTable, fingersTable, clothTable } = require('./tables.cjs');

// each point keeps the weights the original has, in hundredths and for all four joints: with fewer two points in one place could part
const WEIGHTS = { steps: 100, joints: 4 };

const [, , file, kind, folder] = process.argv, glb = fs.readFileSync(file), header = JSON.parse(glb.subarray(20, 20 + glb.readUInt32LE(12)));
const { pkx } = convert(glb, { decodeImage: bytes => decodePng(Buffer.from(bytes), { maxSide: 8192 }), weights: WEIGHTS }),
  model = modelOf(parseModel(pkx), header), write = (name, bytes) => fs.writeFileSync(path.join(folder, name), bytes);

write('battle.pkx', battleFile(model, pkx, hero(kind)));
write('dance.bin', danceTable(model, fit(model, new Hero(asDrawn(parseModel(colosseumPkx(hero('wes'))))))));
write('fingers.bin', fingersTable(model));
if (model.cloth) write('cloth.bin', clothTable(model.body, model.cloth));
