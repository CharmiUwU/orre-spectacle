'use strict';
// The model's own hand: its axes (x along the fingers, y out of its back, z to the thumb; a right hand is mirrored onto a left one), its joints and its skin.
// A shape is fifteen quaternions: the turn of each joint, thumb to little finger, three each, on the one before it (hand.py). It is laid on the model's own
// fingers so that every bone points where the source hand's would.
const {
  mul3, transpose3, apply3, turnBetween, RAD, I3, Z, add, sub, times, dot, cross, size, unit, median, about, matrixOf, between, gapTo,
} = require('./geometry.cjs');

const FINGERS = [...'ABCDE'].flatMap(finger => [0, 1, 2].map(joint => finger + joint));
const FOUR = [1, 2, 3, 4];                                              // all but the thumb
const THREE = [0, 1, 2];                                                // the joints of a finger
const THUMB = mul3(about([0, 0, 1], -51.6 * RAD), about([0, 1, 0], -17 * RAD));   // how the thumb lies in the source hand when nothing is bent
// the roots of its fingers, seen along them from the wrist: out of the back, to the thumb (cm)
const ROOTS = [[-1.44, 3.06], [-0.03, 2.27], [0.39, 0], [-0.06, -2], [-0.52, -4.01]];
const KNUCKLES = 7.3;                                                   // from its wrist to them
const THICK = [0.09, 0.14];                                             // half the thickness of fingers and palm where a model has no hand to measure

/** a finger's own hinge: more than 0 bends it to the palm */
const hinge = angle => about(Z, -angle);
/** how far a joint is closed, by the direction of its bone */
const bendOf = q => { const m = matrixOf(q); return Math.atan2(-m[1], m[0]); };
/** a turn seen in the mirror */
const flip = m => [m[0], -m[1], m[2], -m[3], m[4], -m[5], m[6], -m[7], m[8]];

/** a mitten's one row of joints laid side by side four times, as the fingers of a hand of its length lie (at rest the palm looks down and to the body) */
function spreadMitten(places, wrist) {
  const front = [0, 0, 1], x = unit(sub(places[4], places[3])), z = unit(sub(front, times(x, dot(front, x))));
  const scale = size(sub(places[3], wrist)) / KNUCKLES, middle = (ROOTS[1][1] + ROOTS[4][1]) / 2;
  for (const c of FOUR) for (const k of THREE) places[c * 3 + k] = add(places[c * 3 + k], times(z, (ROOTS[c][1] - middle) * scale));
}

/** The hand at rest, or null where the model has none: its joints, its axes (columns), the places of the joints in them, how each bone has to be turned to lie
 *  as the source's, how long it is and its skin. */
function handOf(body, { side, hand }) {
  // (a mitten with joints of its own has one row for the thumb and one for the four fingers)
  const joints = FINGERS.map(finger => {
    const j = body.find(`${side}Finger${finger}`);
    return j >= 0 || finger < 'C' ? j : body.find(`${side}FingerB${finger[1]}`);
  });
  if (joints.some(j => j < 0)) return null;
  const wrist = body.at(hand), at = joints.map(j => body.at(j));
  if (joints[3] === joints[12]) spreadMitten(at, wrist);
  const x = unit(FOUR.map(c => unit(sub(at[c * 3 + 1], at[c * 3]))).reduce((a, b) => add(a, b)));
  const across = sub(at[3], at[12]), z0 = unit(sub(across, times(x, dot(across, x)))), y0 = cross(z0, x), way = side === 'L' ? 1 : -1;
  // the row of the knuckles is an arch, the thumb's root lies below it: turned about the fingers' line until they fit the source's
  let a = 0, b = 0;
  ROOTS.forEach(([y, z], c) => {
    const v = sub(at[c * 3], wrist), u = dot(v, y0) * way, w = dot(v, z0);
    a += u * z - w * y;
    b += u * y + w * z;
  });
  const roll = Math.atan2(a, b) * way, y = sub(times(y0, Math.cos(roll)), times(z0, Math.sin(roll))), axes = [...x, ...y, ...cross(x, y)];
  const into = v => { const q = apply3(transpose3(axes), sub(v, wrist)); return side === 'L' ? q : [q[0], -q[1], q[2]]; };
  const places = at.map(into), base = FINGERS.map((_, i) => {
    const k = Math.floor(i / 3) * 3 + Math.min(i % 3, 1), rest = i < 3 ? THUMB : I3;
    return mul3(transpose3(rest), turnBetween(unit(sub(places[k + 1], places[k])), rest.slice(0, 3)));
  });
  const own = { side, hand, joints, axes, into, places, base, long: size(places[6]) };
  own.skin = skinOf(own, body);
  own.thick = thicknessOf(own);
  return own;
}

/** the hand's own points in its axes, each with the fingers' weights on it, and its triangles: finger by finger, and the palm's */
function skinOf(h, body) {
  const onArm = body.names.map(name => new RegExp(`^${h.side}(Hand|ForeArm)`).test(name || '')), known = new Map(), points = [];
  const take = i => {
    if (known.has(i)) return known.get(i);
    const { at, parts } = body.points[i], weights = new Map();
    let own = 0, near = 0, main = -1, most = 0.5;
    for (const { joint, weight } of parts) {
      const finger = body.finger[joint], mine = finger && finger.side === h.side;
      if (mine) { weights.set(finger.index, (weights.get(finger.index) || 0) + weight); own += weight; }
      if (mine || onArm[joint]) near += weight;
    }
    for (const [k, weight] of weights) if (weight > most) { most = weight; main = k; }
    if (main < 0 && own > 0.5) main = [...weights].reduce((a, b) => (b[1] > a[1] ? b : a))[0];
    known.set(i, near > 0.5 ? points.push({ at: h.into(at), weights: [...weights], rest: 1 - own, main }) - 1 : -1);
    return known.get(i);
  };
  const fingers = FINGERS.map(() => []), palm = [];
  for (const triangle of body.triangles) {
    const own = triangle.map(take);
    if (own.some(i => i < 0)) continue;
    const on = own.map(i => points[i].main), top = Math.max(...on);
    if (top >= 0 && on.filter(v => v >= 0).length > 1) fingers[top].push(own); else palm.push(own);
  }
  // a mitten: some of the four fingers have no skin of their own, all four move as one
  const mitten = FOUR.some(c => !fingers[c * 3 + 1].length || !fingers[c * 3 + 2].length) && FOUR.some(c => fingers[c * 3 + 2].length);
  if (mitten) for (const k of THREE) {
    const all = FOUR.flatMap(c => fingers[c * 3 + k]);
    for (const c of FOUR) fingers[c * 3 + k] = all;
  }
  return { points, fingers, palm, mitten };
}
/** half the thickness of the fingers and of the palm */
function thicknessOf(h) {
  const fingers = [], palm = [];
  for (const { at, main } of h.skin.points) {
    if (main > 2) {
      const k = main % 3 < 2 ? main : main - 1, from = h.places[k], line = sub(h.places[k + 1], from), v = sub(at, from),
        t = Math.max(0, dot(v, line) / dot(line, line));
      fingers.push(size(sub(v, times(line, t))));
    } else if (main < 0 && at[0] > h.long * 0.3 && at[0] < h.long * 0.8) palm.push(at[1]);
  }
  return [fingers.length > 9 ? Math.max(0.05, Math.min(0.25, median(fingers))) : THICK[0],
    palm.length > 5 ? Math.max(0.08, Math.min(0.35, (Math.max(...palm) - Math.min(...palm)) * 0.4)) : THICK[1]];
}

/** a mitten's four fingers all as the middle of them */
const asOne = shape => shape.map((q, i) => {
  const k = i % 3;
  return i < 3 ? q : between(between(shape[3 + k], shape[6 + k], 0.5), between(shape[9 + k], shape[12 + k], 0.5), 0.5);
});
/** where the joints are and how they are turned in the hand's axes, for a shape; of one finger alone where `only` names it */
function pose(h, shape, only = -1) {
  const turns = [], turned = [], places = [];
  if (h.skin.mitten) { shape = asOne(shape); if (only > 0) only = -1; }
  for (let i = 0; i < 15; i++) {
    if (only >= 0 && Math.floor(i / 3) !== only) continue;
    const m = matrixOf(shape[i]), root = i % 3 === 0;
    turns[i] = root ? m : mul3(turns[i - 1], m);
    turned[i] = mul3(turns[i], h.base[i]);
    places[i] = root ? h.places[i] : add(places[i - 1], apply3(turned[i - 1], sub(h.places[i], h.places[i - 1])));
  }
  return { turned, places };
}
/** the turns of the fifteen joints on the hand, as the model's own space has them */
function turnsOf(h, shape) {
  const back = transpose3(h.axes);
  return pose(h, shape).turned.map(turn => mul3(h.axes, mul3(h.side === 'L' ? turn : flip(turn), back)));
}
/** where a point of the skin goes with its joints */
function moved(h, { turned, places }, i) {
  const { at, weights, rest } = h.skin.points[i];
  if (!weights.length) return at;
  let out = times(at, rest);
  for (const [k, weight] of weights) {
    const q = turned[k] ? add(places[k], apply3(turned[k], sub(at, h.places[k]))) : at;
    out = [out[0] + q[0] * weight, out[1] + q[1] * weight, out[2] + q[2] * weight];
  }
  return out;
}
/** a place in the hand's axes as the model has it, from the hand's joint, at rest */
const onModel = (h, [x, y, z]) => apply3(h.axes, [x, h.side === 'L' ? y : -y, z]);

/** how far each of the three parts of a finger's skin is from a ball; below 0: inside it */
function gaps(h, shape, finger, centre, radius) {
  const now = pose(h, shape, finger), seen = new Map();
  const at = i => { if (!seen.has(i)) seen.set(i, moved(h, now, i)); return seen.get(i); };
  return THREE.map(k => {
    let least = 9;
    for (const [a, b, c] of h.skin.fingers[finger * 3 + k]) { const gap = gapTo(centre, at(a), at(b), at(c)) - radius; if (gap < least) least = gap; }
    return least;
  });
}

module.exports = { FINGERS, FOUR, THREE, THICK, hinge, bendOf, handOf, asOne, pose, turnsOf, moved, onModel, gaps };
