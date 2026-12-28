'use strict';
// Both hands of a model, and what they do in the battle motions. XD's heroes have one joint for four fingers and one for the thumb, so the shape of a hand
// cannot come from them: it comes from Sword's trainer (sword_hands.py). In the throw the hand holds the ball and lets it go; in all other motions the
// hero's block of fingers says how far a hand is open or closed.
const { size, clamp, smooth, between } = require('./geometry.cjs');
const { FINGERS, handOf, onModel } = require('./hand.cjs');
const { limited, closing } = require('./fist.cjs');
const { BALL, PALM, holding } = require('./grasp.cjs');
const { inSleeve, onSleeve, onCloth, cuffOf, inCuff } = require('./sleeve.cjs');
const { shapes } = require('./kit.cjs');

/** the left and the right hand (hand.cjs), null for one that is not there; palms: closedSleeves */
function handsOf(body, palms) {
  return body.sides.map((limb, i) => {
    const h = handOf(body, limb), cloth = size(palms[i]);
    if (!h) return null;
    h.shares = closing(h);
    if (cloth) inSleeve(h, body, limb.fore); else h.cuff = cuffOf(h, body, limb.fore);
    if (limb.side === 'R' && h.skin.palm.length) h.grip = cloth ? onSleeve(h, BALL, PALM, cloth) : holding(h, shapes.grip, BALL);
    return h;
  });
}
/** where the thrown ball lies in the right hand: { joint: the ball's own, hand, at: from the hand's joint, at rest }, or null */
function ballOf(body, h, palm) {
  const joint = body.find('REffBall'), limb = body.sides[1];
  if (h) return h.grip ? { joint, hand: limb.hand, at: onModel(h, h.grip.centre) } : null;
  return size(palm) < 0.01 ? null : { joint, hand: limb.hand, at: onCloth(body, limb, palm)(BALL) };
}

/** The shapes of the source's hand as one hand of the model can make them. */
class Shapes {
  constructor(h) { this.h = h; this.cuff = h.cuff; this.kept = new Map(); }
  /** a shape by its name; rest and soft are different for the two hands, let4: the fifth picture of the hand that lets go */
  named(name) {
    const { h } = this;
    if (name === 'grip' && h.grip) return h.grip.turns;                 // (made for this hand already)
    if (!this.kept.has(name)) {
      const source = name === 'rest' || name === 'soft' ? shapes[name + h.side] : name.startsWith('let') ? shapes.let[+name.slice(3)] : shapes[name];
      const own = limited(h.shares, source);
      const under = this.cuff && inCuff(h, this.cuff, own);
      if (!under) this.cuff = null;
      this.kept.set(name, under || own);
    }
    return this.kept.get(name);
  }
  /** one joint of a shape, or of the resting hand on its way to it */
  joint([, name, share], i) { return share ? between(this.named('rest')[i], this.named(name)[i], share) : this.named(name)[i]; }
}

// The hero's block of fingers, in degrees more closed than at rest: from open over the loose hand to the fist.
// (the little finger leads: frames the others are behind it)
const PATH = [[-28, 'call'], [0, 'rest'], [26, 'soft', 0.45], [70, 'fist']], LAG = [0.8, 1.2, 0.8, 0.4, 0];
// The throw has 35 frames: the ball is held until the arm is at its fastest with the palm to the front, then the hand springs open and falls loose. The
// other hand opens as that arm swings back. In the command the hand held out is open.
const THROW = 1, COMMAND = 2, ONCE = [THROW, 8, 9];                     // motions of the battle by their slots; ONCE: all others go round and round
const KEYS = {
  [THROW]: {
    R: [[0, 'grip'], [18.4, 'grip'], [20, 'let4'], [21, 'let6'], [22, 'let8'], [23, 'let11'], [24.4, 'let14'], [26, 'let17'], [34, 'rest']],
    L: [[0, 'rest'], [9, 'rest'], [18, 'open'], [24, 'open'], [34, 'rest']] },
  [COMMAND]: { R: [[0, 'call', 0.8], [15, 'call'], [30, 'call', 0.8]] } };
const OFF = 20;                                                         // the frame at which the ball leaves the hand
const EARLY = 1.9;                                                      // the thumb lets go of it first, by so many frames

/** a joint by how far the hero's hand is closed */
function byCurl(own, curl, i) {
  let k = 0;
  while (k < PATH.length - 2 && curl > PATH[k + 1][0]) k++;
  const [a, b] = [PATH[k], PATH[k + 1]];
  return between(own.joint(a, i), own.joint(b, i), clamp((curl - a[0]) / (b[0] - a[0]), 0, 1));
}
/** a joint by the keys of a motion */
function byKeys(own, keys, frame, i) {
  const thumb = i < 3, letting = key => key[1].startsWith('let');
  let k = 0;
  while (k < keys.length - 2 && frame > keys[k + 1][0] - (thumb && keys[k + 1][1] === 'grip' ? EARLY : 0)) k++;
  const [a, b] = [keys[k], keys[k + 1]], early = thumb && a[1] === 'grip' && b[1] !== 'grip' ? EARLY : 0, t = (frame - a[0] + early) / (b[0] - a[0] + early);
  return between(own.joint(a, i), own.joint(b, i), letting(a) && letting(b) ? clamp(t, 0, 1) : smooth(t));
}
/** The fifteen turns of a hand at a frame of a battle motion; own: its Shapes, curl(frame): how far the hero's hand is closed */
function handAt(own, motion, frame, frames, curl) {
  const { h } = own, throws = motion === THROW && h.side === 'R';
  if (h.fixed) {
    const t = throws && h.grip ? smooth((frame - OFF) / 3) : 1;
    return t < 1 ? h.fixed.map((q, i) => between(h.grip.turns[i], q, t)) : h.fixed;
  }
  const keys = (KEYS[motion] || {})[h.side], once = ONCE.includes(motion);
  return FINGERS.map((_, i) => {
    const lag = LAG[Math.floor(i / 3)], late = frame - lag;
    if (keys) return byKeys(own, keys, once && !throws ? frame - lag * 0.6 : frame, i);
    return byCurl(own, curl(once ? Math.max(0, late) : (late + frames) % frames), i);
  });
}

module.exports = { THROW, OFF, handsOf, ballOf, Shapes, handAt };
