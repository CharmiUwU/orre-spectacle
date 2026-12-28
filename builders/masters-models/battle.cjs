'use strict';
// A trainer's battle file as XD's heroes have theirs: the model on its own skeleton with its own weights, the hero's motions moved onto it, and the hero's
// list of motions, in which each joint it names is made the model's joint of the same part of the body.
const { script } = require('./kit.cjs');
const { placeOf, size, sub } = require('./geometry.cjs');
const { Hero, fit } = require('./hero.cjs');
const { Shapes } = require('./hands.cjs');
const { retarget, IDLE } = require('./retarget.cjs');
const { colosseumPkx } = script('xd-disc'), { parseModel, parseClip } = script('hsd-model'), { asDrawn } = script('imported-hero'),
  snag = script('hero-snag'), field = script('hero-field');

// Colosseum's layout, in which the launcher builds: the header, a slot of the list, the joints named in it
const HEAD = 0x40, SLOT = 0xd0, JOINTS_AT = 0x4c, JOINTS = 16;
const NO_PART = [0x18, 0x1c, 0x20];                                     // its joints for moving eyes and the like: none
// XD's: what is kept of the hero's header, the four things that move on their own (each 19 bytes), the joint the camera looks at
const XD_HEAD = 0x84, KEPT = 0x18, PARTS = 0x1c, PART = 19, HEAD_JOINT = 0x6e;
const MOTIONS = 11;                                                     // the slots a battle plays
const EXACT = [1e-4, Math.PI / 3600, 2e-3];                             // how close the written curves stay to the motion: size, turn, place
// the two joints the game has above the model's own; what is nowhere on the body goes to the first after them
const OWN = 2;
const aligned = n => (n + 31) & ~31;
const datOf = pkx => Buffer.from(pkx.subarray(HEAD, HEAD + pkx.readUInt32BE(0)));

/** which joint of the model stands for one of the hero's: that of the same name, else that of the nearest joint above it which has one */
function sameJoint(body, { source, roles, rest }) {
  const names = new Map(Object.entries(roles).map(([role, j]) => [j, role.replace(/Fingers$/, 'EffBall').replace(/Thumb$/, 'FingerA0')])),
    spot = j => placeOf(rest[j]);
  // (an extra joint outside the body's tree, as the hand's ball point has one under the root: the joint of the body at the same place)
  const near = j => [...names.keys()].reduce((best, k) => { const far = size(sub(spot(k), spot(j))); return far < best[1] ? [k, far] : best; }, [-1, 1.5])[0];
  return j => {
    for (let k = j; k >= 0; k = source.joints[k].parent) { const at = body.find(names.get(k)); if (at >= 0) return at; }
    const at = size(spot(j)) > 1 ? body.find(names.get(near(j))) : -1;
    return at >= 0 ? at : OWN;
  };
}

/** model: model.cjs, pkx: its converted file as the launcher makes it, heroPkx: the hero's battle file out of XD */
function battleFile(model, pkx, heroPkx) {
  const { body, hands } = model, own = colosseumPkx(heroPkx), dat = datOf(own), slots = field.clipSlots(dat), longer = field.longerClips(dat, slots),
    source = parseModel(field.asPkx(dat));
  const rig = snag.rigOfModel(source), hero = new Hero(asDrawn(source)), fitted = fit(model, hero), rest = Float32Array.from(body.base),
    shapes = hands.map(h => h && new Shapes(h)), motions = new Map();
  for (let slot = MOTIONS - 1; slot >= 0; slot--) motions.set(snag.slotClip(heroPkx, slot), slot);      // (which motion each clip is: the hands go by it)
  const clips = slots.map(() => null), first = slots.findIndex((_, i) => motions.get(i) === IDLE);
  let standing = null;
  for (const i of [first, ...slots.keys()]) {                           // (the others go by what the arms do in the standing motion)
    if (!slots[i] || clips[i]) continue;
    const { frames, values } = snag.withLimbsSet(source, rig, parseClip(longer, i), { pins: true }), { end, flags } = slots[i];
    const moved = retarget(model, fitted, shapes, { frames, values, motion: motions.get(i) }, standing);
    if (i === first) standing = moved.standing;
    field.steadyTurns(moved.values, frames, rest);
    clips[i] = { samples: frames, values: moved.values, end, flags };
  }
  const moving = field.movedChannels(clips.filter(Boolean), rest);
  for (let j = 0; j < OWN; j++) moving[j].clear();
  const made = field.fieldDat(datOf(pkx), clips, moving, EXACT);

  const count = own.readUInt32BE(8), list = Buffer.from(own.subarray(HEAD + aligned(own.readUInt32BE(0)) + aligned(own.readUInt32BE(4)))),
    head = Buffer.from(own.subarray(0, HEAD)), same = sameJoint(body, hero);
  head.writeUInt32BE(made.length, 0);
  head.writeUInt32BE(0, 4);
  for (const at of NO_PART) head.writeInt32BE(-1, at);
  for (let i = 0; i < count; i++) for (let k = 0; k < JOINTS; k++) {
    const at = i * SLOT + JOINTS_AT + k * 4, joint = list.readInt32BE(at);
    if (joint >= 0) list.writeInt32BE(same(joint), at);
  }
  const out = snag.xdOf(Buffer.concat([head, made, Buffer.alloc(aligned(made.length) - made.length), list]));
  heroPkx.copy(out, KEPT, KEPT, XD_HEAD);
  for (let k = 0; k < 4; k++) {
    const at = PARTS + k * PART;
    out[at] = 0;
    out.fill(0xff, at + 2, at + PART - 1);
    out[at + PART - 1] = 0;
  }
  out.writeUInt16BE(body.find('Head'), HEAD_JOINT);
  return out;
}

module.exports = { battleFile };
