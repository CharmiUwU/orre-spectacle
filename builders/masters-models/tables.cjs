'use strict';
// The tables by which the game moves a trainer itself, in the Z-Move dances and in the Dynamax throw, where Wes's joints are the source: dance.bin for the
// body and all that hangs (host/xd_masters.inc reads it), fingers.bin for the hands (host/xd_mhands.inc) and cloth.bin for a skirt or coat that is laid
// over the legs (host/xd_drape.inc).
const { placeOf, size } = require('./geometry.cjs');
const { THICK, onModel } = require('./hand.cjs');
const { Shapes } = require('./hands.cjs');
const { HIGH, ROUND, TALL, WIDE, headOf } = require('./head.cjs');
const { holding } = require('./grasp.cjs');
const { onSleeve, onCloth } = require('./sleeve.cjs');
const { LIMBS, FROM_ABOVE } = require('./hanging.cjs');
const { shareOf } = require('./posture.cjs');
const { PARTS } = require('./cloth.cjs');
const { shapes } = require('./kit.cjs');

const NONE = [0, 0, 0], FLOOR = 0.15;
// the balls of the Dynamax throw in the hand: the small one, the same as it swells, the great one
const BALLS = [4.02, 4.71, 13.65].map(v => v * 0.108);
const SHAPES = 9 + 15 * 9 + 5 + 5 * 60;                                 // how many numbers of a hand in fingers.bin are nothing where there are no fingers

/** a file of numbers of four bytes each, the lowest first */
class Table {
  constructor(magic, version) { this.parts = [Buffer.from(magic)]; this.whole(version); }
  whole(...list) { const b = Buffer.alloc(4 * list.length); list.forEach((v, i) => b.writeInt32LE(v, 4 * i)); this.parts.push(b); }
  real(...list) { const b = Buffer.alloc(4 * list.length); list.forEach((v, i) => b.writeFloatLE(v, 4 * i)); this.parts.push(b); }
  bytes() { return Buffer.concat(this.parts); }
}

/** fitted: Wes's joints laid on the model's (hero.cjs) */
function danceTable({ body, legs, loose, flesh, tips, arms, palms }, { hero: { source, roles, rest, turns }, lay, scale }) {
  const out = new Table('MDNC', 8), [left, right] = body.sides, chest = body.find('Spine1');
  out.whole(body.names.length, source.joints.length);
  out.real(scale);
  out.whole(body.hips, roles.Hips, roles.Spine1, left.leg, right.leg);
  for (const [a, b] of LIMBS) out.whole(body.find(a), b === 'Knees' ? -2 : body.find(b));
  body.names.forEach((name, j) => {
    const role = body.role[j], finger = body.finger[j], [, side] = /^([LR])ForeArm$/.exec(name) || [], strap = body.packStrap(j), h = loose[j];
    // how it is turned: 1 as Wes's joint, 2 the same and with half of the wrist's turn, 3 a share of the turn of Wes's one joint of the fingers, 4 as the
    // chest, 0 with the joint above it
    const curl = finger ? roles[finger.side + (finger.thumb ? 'Thumb' : 'Fingers')] : -1, way = role ? (side ? 2 : 1) : curl >= 0 ? 3 : strap ? 4 : 0;
    const by = side || finger ? body.find(`${side || finger.side}Hand`) : strap ? chest : -1;
    out.whole(body.parents[j], role ? roles[role] : -1, way, by, curl);
    out.real(finger ? shareOf(finger) : 0, ...body.offset[j], ...lay[j]);
    out.whole(h ? h.next : -1);
    out.real(h ? h.share : 0);
    out.whole(h ? (h.swing ? 2 : 0) + (/Hips|Thigh|Leg|Spine0/.test(h.top) ? 0 : 1) : 0);
    out.real(...((h && h.swing) || [0, -1, 0]), h ? h.most : 0.7, 0, 0, 0, 0, 0, h ? Math.min(FLOOR, body.at(h.next)[1]) : 0);
    out.real(...LIMBS.map(([a, b]) => (h && !(b === 'Knees' && !FROM_ABOVE.test(h.top)) && !(h.points && /Thigh|Leg/.test(a)) ? h.room[a] : 0)));
  });
  turns.forEach((turn, j) => out.real(...turn, ...placeOf(rest[j])));
  for (const leg of legs) { out.whole(leg.a, leg.b); out.real(...leg.dir, leg.radius, leg.more); }
  const cloth = loose.flatMap((h, j) => (h && h.points ? [j] : [])),
    four = (list, of, none) => Array.from({ length: 4 }, (_, i) => (list[i] ? of(list[i]) : none));
  out.whole(cloth.length);
  for (const j of cloth) {
    const { points, out: side, beside } = loose[j];
    out.whole(j, points.length);
    out.real(...side);
    for (const { at, low, sides } of points) out.real(...at, low, ...sides.flatMap(leg => [...leg.side, leg.room]));
    out.whole(...four(beside, other => cloth.indexOf(other.j), -1));
    out.real(...four(beside, other => other.share, 0));
  }
  out.whole(flesh.length);
  for (const part of flesh) { out.whole(part.a, part.b); out.real(...part.line, ...part.front, ...part.left, part.long, ...part.thick.flat()); }
  body.sides.forEach(({ toe }, i) => { out.whole(toe); out.real(body.at(toe)[1], ...tips[i]); });
  out.real(...arms.flat(), ...palms.flat());
  return out.bytes();
}

/** The motion of the fingers is the same for all (hands_file.py); here is what is this model's own: how its fingers lie, how far they close, how they go
 *  round the throw's balls, where those lie in the hand, and how far the head stands out */
function fingersTable({ body, hands, palms, carried, skull }) {
  const out = new Table('MDFG', 1);
  out.whole(body.names.length);
  hands.forEach((h, i) => {
    const limb = body.sides[i], cloth = size(palms[i]);
    if (!h) {                                                           // no fingers: the ball lies on the sleeve, if there is one
      const at = cloth < 0.01 ? null : onCloth(body, limb, palms[i]);
      out.whole(at ? limb.hand : -1, at ? 4 : 0);
      out.real(...Array(SHAPES).fill(0), ...BALLS.flatMap(radius => (at ? at(radius) : NONE)), ...THICK, 0);
      return;
    }
    const round = [[shapes.max, 0.94], [shapes.max, 0.94], [h.side === 'L' ? shapes.giantL : shapes.giant, 1.04]].map(([shape, far], k) => (
      (h.fixed ? onSleeve(h, BALLS[k], far, cloth) : holding(h, shape, BALLS[k], far)) || { turns: shape, centre: null }));
    const straight = Array.from({ length: 15 }, () => [0, 0, 0, 1]);
    out.whole(h.hand, (h.fixed ? 1 : 0) + (h.skin.mitten ? 2 : 0));
    out.real(...h.axes, ...h.base.flat(), ...h.shares);
    for (const turns of [h.fixed || straight, new Shapes(h).named('fist'), ...round.map(grip => grip.turns)]) out.real(...turns.flat());
    out.real(...round.flatMap(({ centre }) => (centre ? onModel(h, centre) : NONE)), ...h.thick, h.stiff || 0);
  });
  const fingers = body.finger.flatMap((finger, j) => { const i = finger ? 'LR'.indexOf(finger.side) : -1; return hands[i] ? [[j, i, finger.index]] : []; });
  out.whole(fingers.length, ...fingers.flat(), carried.all.length, ...carried.all, body.find('REffBall'));
  const head = headOf(body);
  out.whole(head ? head.joint : -1);
  out.real(...(head ? [...head.at, ...head.reach] : Array(3 + HIGH * ROUND).fill(0)));
  out.whole(skull ? skull.joint : -1);
  out.real(...(skull ? [skull.usual, skull.left, ...skull.at, ...skull.reach] : [1, 1, 0, 1, 0, ...Array(TALL * WIDE).fill(0)]));
  return out.bytes();
}

/** cloth: what is laid over the legs (cloth.cjs) */
function clothTable(body, { nodes, node, points, links, others, legs, least, high, stand }) {
  const out = new Table('MCLO', 5), empty = { joint: 0, node: -1, weight: 0, along: 0, from: NONE };
  const spot = ({ parts }) => {
    out.whole(parts.length);
    for (let i = 0; i < PARTS; i++) {
      const { joint, node: k, weight, along, from } = parts[i] || empty;
      out.whole(joint, k);
      out.real(weight, along, ...from);
    }
  };
  out.whole(body.names.length, nodes.length, points.length, links.length, others.length);
  out.real(least, high, ...stand);
  for (const { joint, next, up, share, arm, first, out: side } of nodes) {
    const above = node.has(up) ? node.get(up) : -1;
    out.whole(joint, next, up, above, above >= 0 && nodes[above].next === joint ? 1 : 0);
    out.real(share, ...arm, ...first, ...side);
  }
  for (const { joint, place } of others) { out.whole(joint); out.real(...place); }
  for (const { a, b, knee, dir, more, place, thick, long } of legs) { out.whole(a, b, knee ? 1 : 0); out.real(...dir, more, ...place, ...thick, long); }
  for (const p of points) { out.real(p.low); spot(p); for (const { side, far, more, share } of p.sides) out.real(...side, far, more, share); }
  for (const { a, b, most } of links) { spot(a); spot(b); out.real(most); }
  return out.bytes();
}

module.exports = { danceTable, fingersTable, clothTable };
