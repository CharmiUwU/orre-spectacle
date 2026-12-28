'use strict';
// A model as the motions see it: its joints with their names and places at rest, and its drawn points and triangles.
const { worlds, restValues, restVertices, jointLocal } = require('./kit.cjs').script('hero-retarget');
const { rotationOf, placeOf, mul3, apply3, add } = require('./geometry.cjs');

// The joints of the body itself, by the names all models of Masters use; XD's heroes have the same.
const LIMBS = ['Shoulder', 'Arm', 'ForeArm', 'Hand', 'Thigh', 'Leg', 'Foot', 'Toe'];
const ROLES = new Set(['Hips', 'Spine0', 'Spine1', 'Neck', 'Head', ...['L', 'R'].flatMap(side => LIMBS.map(name => side + name))]);
const FINGER = /^([LR])Finger([A-E])([0-2])$/;

class Body {
  /** target: the converted model as the launcher reads it; header: the JSON of its .glb */
  constructor(target, header) {
    const { gown, slim } = header.asset.extras || {}, { joints, shapes, draw } = target;
    this.target = target;
    this.gown = gown || 0;                                        // how its skirt or coat is treated, see cloth.cjs
    this.slim = slim || null;
    this.names = [null, null, ...header.skins[0].joints.map(node => header.nodes[node].name)];      // (the game has two joints above the model's own)
    if (joints.length !== this.names.length) throw new Error('the model has other joints than its file');
    this.index = new Map(this.names.map((name, j) => [name, j]));
    this.parents = joints.map(joint => joint.parent);
    this.children = this.names.map(() => []);
    this.parents.forEach((up, j) => { if (up >= 0) this.children[up].push(j); });
    this.role = this.names.map(name => (ROLES.has(name) ? name : null));
    this.finger = this.names.map(name => {
      const [, side, finger, joint] = FINGER.exec(name || '') || [];
      return side ? { side, thumb: finger === 'A', joint: +joint, index: 'ABCDE'.indexOf(finger) * 3 + +joint } : null;
    });

    this.base = restValues(target);                               // nine numbers for each joint: scale, turn and place on the one above
    this.rest = worlds(target, this.base);                        // the same in the world, 4 x 4 numbers
    this.turns = this.rest.map(rotationOf);
    this.local = this.names.map((_, j) => rotationOf(jointLocal([1, 1, 1], this.base.slice(j * 9 + 3, j * 9 + 6), [0, 0, 0])));
    this.offset = this.names.map((_, j) => this.base.slice(j * 9 + 6, j * 9 + 9));
    this.sides = [...'LR'].map(side => this.limbs(side));
    this.hips = this.find('Hips');
    this.kept = new Map();                                        // (followers)

    // every drawn point at rest, with the joint that moves it most and all that move it
    const { vertices } = restVertices(target), parts = shapes.flatMap(shape => Array.from(shape.drawIndex, d => draw[d].parts));
    if (vertices.length !== parts.length) throw new Error('some points of the model are on no joint');
    this.points = vertices.map(({ at, joint }, i) => ({ at, joint, parts: parts[i] }));
    this.triangles = [];
    let first = 0;
    for (const shape of shapes) {
      for (let i = 0; i + 2 < shape.index.length; i += 3) this.triangles.push([0, 1, 2].map(k => first + shape.index[i + k]));
      first += shape.drawIndex.length;
    }
    this.flesh = new Map();                                       // the places of the points each joint moves most
    for (const { at, joint } of this.fullLegs(this.points)) {
      if (!this.flesh.has(joint)) this.flesh.set(joint, []);
      this.flesh.get(joint).push(at);
    }
  }
  limbs(side) {
    const [shoulder, arm, fore, hand, thigh, leg, foot, toe] = LIMBS.map(name => this.find(side + name));
    const fingers = this.names.flatMap((_, j) => (this.finger[j] && this.finger[j].side === side ? [j] : []));
    return { side, shoulder, arm, fore, hand, thigh, leg, foot, toe, fingers };
  }
  find(name) { return this.index.get(name) ?? -1; }
  /** a joint's place at rest */
  at(j) { return placeOf(this.rest[j]); }
  /** a backpack's strap over the shoulder: it goes where the collarbone goes, but turns as the chest and the bag do */
  packStrap(j) { return /bag_?belt|ruck/i.test(this.names[j] || '') && /^[LR]Shoulder$/.test(this.names[this.parents[j]] || ''); }
  /** for every joint: is it one of these or below one? */
  below(tops) {
    return this.names.map((_, j) => {
      for (let k = j; k > 0; k = this.parents[k]) if (tops.includes(k)) return true;
      return false;
    });
  }
  /** all joints below one, parents first: [joint, does it turn along with the one above it?] */
  followers(top) {
    if (!this.kept.has(top)) {
      const on = this.below([top]), along = j => !this.role[j] && !/Finger/.test(this.names[j]) && !this.packStrap(j);
      this.kept.set(top, this.names.flatMap((_, j) => (on[j] && j !== top ? [[j, along(j)]] : [])));
    }
    return this.kept.get(top);
  }
  /** points with those of the legs where they really are: thighs and knees that a long gown hides are drawn slimmer under it.
   *  slim: for each leg from which height on, up to which height it gets narrower, and what is left of its width there */
  fullLegs(points) {
    if (!this.slim) return points;
    return points.map(point => {
      const [, side] = /^([LR])(Thigh|Leg)$/.exec(this.names[point.joint] || '') || [], [low, high, width] = (side && this.slim[side]) || [Infinity],
        y = point.at[1];
      if (y <= low) return point;
      const { thigh, leg, foot } = this.sides['LR'.indexOf(side)], knee = this.at(leg),
        [from, to] = y > knee[1] ? [knee, this.at(thigh)] : [knee, this.at(foot)];
      const s = (y - from[1]) / (to[1] - from[1] || 1), t = Math.min(1, (y - low) / (high - low)), k = 1 / (1 - (1 - width) * t * t * (3 - 2 * t));
      return { ...point, at: point.at.map((v, i) => { const line = from[i] + (to[i] - from[i]) * s; return i === 1 ? y : line + (v - line) * k; }) };
    });
  }
}

/** The body in one picture of a motion: how every joint is turned in the world, and where it is. */
class Pose {
  constructor(body, turned = [], placed = []) { this.body = body; this.turned = turned; this.placed = placed; }
  copy() { return new Pose(this.body, this.turned.slice(), this.placed.slice()); }
  /** a place given on a joint, in the world */
  on(j, v) { return add(apply3(this.turned[j], v), this.placed[j]); }
  /** everything below a joint placed again; what has no turn of its own turns with the joint above it */
  follow(top) {
    const { parents, local, offset } = this.body;
    for (const [j, along] of this.body.followers(top)) {
      if (along) this.turned[j] = mul3(this.turned[parents[j]], local[j]);
      this.placed[j] = this.on(parents[j], offset[j]);
    }
  }
}

module.exports = { Body, Pose };
