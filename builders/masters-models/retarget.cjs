'use strict';
// A motion of the game's hero on a model: the body, the fingers' own shapes, the thing the trainer carries in the hand, the ball, and over all of that what
// hangs.
const { mul3, transpose3, apply3, eulerOf, I3, sub } = require('./geometry.cjs');
const { turnsOf } = require('./hand.cjs');
const { THROW, OFF, handAt } = require('./hands.cjs');
const { insideOf } = require('./flesh.cjs');
const { bodies } = require('./posture.cjs');
const { carry, keepOut } = require('./carrying.cjs');
const { fall } = require('./falling.cjs');
const { settle, settleCloth } = require('./settle.cjs');

const IDLE = 0;                                                         // the battle's motion that goes round and round
const FLIGHT = [0.3, 1.2, 3.3];                                         // the way of the thrown ball from picture to picture, in the hero's units
const GONE = [0.001, 0.001, 0.001];                                     // the size of what is put away

/** for each picture the turns of the fingers of both hands: the battle's shapes, or those round the thing in the left hand; own: the hands' Shapes */
function fingersOf({ hands, carried }, own, { motion, frames }, pictures) {
  const closed = hands.map(h => h && pictures.map(picture => picture.closed(h.side)));
  const at = (list, t) => { const i = Math.floor(t), k = t - i; return list[Math.min(i, frames - 1)] * (1 - k) + (k ? list[(i + 1) % frames] * k : 0); };
  return pictures.map((_, f) => hands.map((h, i) => {
    if (h) return turnsOf(h, i === 0 && carried.shape ? carried.shape : handAt(own[i], motion, f, frames, t => at(closed[i], t)));
    return null;
  }));
}

/** clip: { frames, values: the hero's, motion: which of the battle's motions it is, or undefined: then the fingers follow the hero's and nothing is carried },
 *  standing: what this gave for the standing motion, or null. Gives { values: nine numbers for each of the model's joints in each picture, standing } */
function retarget(model, fitted, own, clip, standing) {
  const { body, hands, carried, ball, loose, cloth } = model, { frames, motion } = clip, count = body.names.length, pictures = fitted.hero.pictures(clip),
    battle = motion !== undefined;
  const { poses, standing: arms } = bodies(model, fitted, pictures, battle ? fingersOf(model, own, clip, pictures) : null, standing);
  const thing = battle && carried.hand ? carried : null, ways = thing && keepOut(thing, poses, motion === IDLE, (...rest) => insideOf(model, ...rest));
  const away = battle ? carried.away : [], moved = new Set([body.hips, ...(battle ? carried.tops : [])]), values = new Float32Array(frames * count * 9),
    kept = [];
  if (battle && ball) moved.add(ball.joint);
  if (cloth) for (const { joint } of cloth.nodes) moved.add(joint);
  let thrown = null;
  poses.forEach((pose, f) => {
    const { turned, placed } = pose;
    if (thing) carry(pose, thing, ways && ways[f]);
    const laid = fall(model, pose, pictures[f]);
    if (laid) kept.push({ hips: turned[body.hips], turned, laid });
    if (battle && ball) {                                               // in the palm; thrown, it flies ahead (the next throw has a ball of its own)
      placed[ball.joint] = pose.on(ball.hand, ball.at);
      if (motion === THROW && f === OFF) thrown = placed[ball.joint];
      if (motion === THROW && f > OFF) placed[ball.joint] = thrown.map((v, k) => v + FLIGHT[k] * fitted.scale * (f - OFF));
    }
    body.parents.forEach((above, j) => {
      const back = transpose3(above >= 0 ? turned[above] : I3),
        place = moved.has(j) ? apply3(back, sub(placed[j], above >= 0 ? placed[above] : [0, 0, 0])) : body.offset[j];
      values.set([...(away.includes(j) ? GONE : body.base.slice(j * 9, j * 9 + 3)), ...eulerOf(mul3(back, turned[j])), ...place], (f * count + j) * 9);
    });
  });
  settle(values, frames, count, loose, motion === IDLE);
  if (cloth) settleCloth(values, model, kept, motion === IDLE);
  return { values, standing: arms };
}

module.exports = { retarget, IDLE };
