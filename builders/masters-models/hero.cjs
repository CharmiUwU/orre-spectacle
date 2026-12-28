'use strict';
// The hero of the game whose motions a model takes over: the joints by the names the models of Masters use for the same, and the single pictures of a motion.
const { skeletonOf, limbs, worlds } = require('./kit.cjs').script('hero-retarget');
const { mul3, transpose3, apply3, rotationOf, turnBetween, I3, sub, dot, size, unit, clamp, placeOf } = require('./geometry.cjs');
const { onArm } = require('./flesh.cjs');

const HEAD_UP = 1.15;                                                   // the middle of a hero's head above its joint

class Hero {
  constructor(source) {
    const skeleton = skeletonOf(source), { spine, arms, legs } = limbs(skeleton);
    this.source = source;
    this.roles = { Hips: spine[0], Spine0: spine[1], Spine1: spine[2], Neck: spine[spine.length - 2], Head: spine[spine.length - 1] };
    for (const [side, i] of [['R', 0], ['L', 1]]) {
      const [Shoulder, Arm, ForeArm, Hand, Fingers] = arms[i], [Thigh, Leg, Foot, Toe] = legs[i].slice(-4);
      const Thumb = source.joints.findIndex((joint, j) => joint.parent === Hand && j !== Fingers && skeleton.middle[j]);
      for (const [name, j] of Object.entries({ Shoulder, Arm, ForeArm, Hand, Fingers, Thumb, Thigh, Leg, Foot, Toe })) this.roles[side + name] = j;
    }
    this.rest = skeleton.world;
    this.turns = this.rest.map(rotationOf);
  }
  /** all pictures of a motion */
  pictures({ frames, values }) {
    const count = this.source.joints.length * 9;
    return Array.from({ length: frames }, (_, f) => new Picture(this, Array.from(values.subarray(f * count, (f + 1) * count))));
  }
}

class Picture {
  constructor(hero, values) {
    this.hero = hero;
    this.world = worlds(hero.source, values);
    this.turns = this.world.map(rotationOf);
  }
  at(role) { return placeOf(this.world[this.hero.roles[role]]); }
  /** how a joint is turned against its rest */
  turn(role) { const j = this.hero.roles[role]; return mul3(this.turns[j], transpose3(this.hero.turns[j])); }
  /** which way a joint looks, about the upright */
  heading(role) { const turn = this.turn(role); return Math.atan2(turn[6], turn[8]); }
  /** how far the block of fingers is closed against its hand, in degrees more than at rest */
  closed(side) {
    const { roles, turns } = this.hero, hand = roles[`${side}Hand`], fingers = roles[`${side}Fingers`];
    const [x, y] = apply3(transpose3(this.turns[hand]), apply3(this.turns[fingers], apply3(transpose3(turns[fingers]), turns[hand].slice(0, 3))));
    return Math.atan2(-y, x) * 57.29578;
  }
  /** a place on the left (0) or right (1) arm, flesh.cjs */
  onArm(side, t) { return onArm(...['Arm', 'ForeArm', 'Hand'].map(name => this.at('LR'[side] + name)), t); }
  /** the way from the bone of a part of the body (flesh.cjs) straight to a place on the arm, or null where that lies on it */
  besides({ bone, end }, side, t) {
    const from = this.at(bone), line = end ? sub(this.at(end), from) : [0, -1, 0], v = sub(this.onArm(side, t), from);
    const along = end ? clamp(dot(v, line) / dot(line, line), 0, 1) : dot(v, line), off = v.map((x, k) => x - line[k] * along);
    return size(off) > 0.1 ? unit(off) : null;
  }
  /** the same from the middle of the head, which lies on the way `up` from its joint */
  besidesHead(role, up, side, t) {
    const off = sub(this.onArm(side, t), this.at(role).map((v, k) => v + up[k] * HEAD_UP));
    return size(off) > 0.1 ? unit(off) : null;
  }
}

/** How the hero's motions are laid on a model: { hero, lay: the turn that lays each joint of the body along the hero's at rest, scale: the model's size to
 *  the hero's }. Trunk, collarbones and feet keep the model's own rest pose, so heels, neck and face stay as they are. */
function fit({ body, hands }, hero) {
  const lay = body.names.map(() => I3), at = name => body.at(body.find(name)), from = name => placeOf(hero.rest[hero.roles[name]]);
  body.sides.forEach(({ side, fore, hand }, i) => {
    for (const [a, b] of [['Arm', 'ForeArm'], ['ForeArm', 'Hand'], ['Thigh', 'Leg'], ['Leg', 'Foot']]) {
      lay[body.find(side + a)] = turnBetween(unit(sub(at(side + b), at(side + a))), unit(sub(from(side + b), from(side + a))));
    }
    // the axes of the model's hand are laid on the hero's, whose joint has them for its own, the right one turned round; without fingers it lies along the
    // forearm
    const h = hands[i], turn = hero.turns[hero.roles[`${side}Hand`]];
    lay[hand] = h ? mul3(side === 'L' ? turn : mul3(turn, [1, 0, 0, 0, -1, 0, 0, 0, -1]), transpose3(h.axes)) : lay[fore];
  });
  const long = place => ['LThigh', 'LLeg', 'LFoot'].map(place).reduce((sum, p, i, all) => (i ? sum + size(sub(p, all[i - 1])) : 0), 0);
  return { hero, lay, scale: long(at) / long(from) };
}

module.exports = { Hero, fit };
