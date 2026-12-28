'use strict';
// A hand round a ball: the ball lies against the model's own palm where the source's lies, and its fingers close until their skin touches it.
const { mul3, apply3, RAD, add, sub, times, cross, unit, about, matrixOf, quaternionOf, gapTo, until } = require('./geometry.cjs');
const { FOUR, THREE, hinge, bendOf, asOne, pose, gaps } = require('./hand.cjs');

const BALL = 0.45;                                                      // the radius of the ball as the game draws it, in the trainers' own units
const PALM = 0.94;                                                      // where it lies along the hand, from the wrist (0) to the knuckles (1)
const TOUCH = 0.004;                                                    // a gap as small as this is none
const LEAST = [10, 12, 8], MOST = [80, 100, 70];                        // how far the joints of a finger are closed at least and at most, in degrees

/** how far a ball is from the palm's skin; a wrist, cuff or bracelet further back than `behind` does not count */
function palmGap(h, centre, radius, behind) {
  let least = 9;
  for (const triangle of h.skin.palm) {
    const [a, b, c] = triangle.map(i => h.skin.points[i].at), low = Math.min(a[0], b[0], c[0]);
    if (low < behind || low > centre[0] + radius + 0.1 || Math.max(a[0], b[0], c[0]) < centre[0] - radius - 0.1) continue;
    const gap = gapTo(centre, a, b, c) - radius;
    if (gap < least) least = gap;
  }
  return least;
}
/** where a ball lies on the palm: its middle. A ball wider than the hand is long lies on the hand alone. `cloth`: how thick a closed sleeve is there */
function onPalm(h, radius, far, cloth = 0) {
  const x = far * h.places[6][0], z = 0.11 * h.places[3][2], behind = 2 * radius > h.long ? 0.3 * h.long : -99;
  let low = -radius;
  while (low > -radius - 1.2 && palmGap(h, [x, low, z], radius, behind) < 0) low -= 0.02;
  low = until(low, low + 0.02, y => palmGap(h, [x, y, z], radius, behind) >= 0, 0.004);
  return [x, cloth ? Math.min(low, -cloth - radius) : low, z];
}

/** A finger closed about its hinges until it touches: all three together as the source holds it, then the outer two, then the tip alone.
 *  set(bends) puts it there and gives the gap of each of its parts, clear(gaps) says whether that is still free. Gives the gaps it ends with. */
function close(set, clear, bends, most, [first, together, outer]) {
  const upTo = share => bends.map((b, k) => Math.min(most[k], b * share));
  let b = upTo(until(first, 2.2, share => clear(set(upTo(share))), together));
  if (set(b)[2] > TOUCH) {
    const bent = t => [b[0], b[1] + (most[1] - b[1]) * t, b[2] + (most[2] - b[2]) * t * 0.6];
    b = bent(until(0, 1, t => clear(set(bent(t))), outer));
  }
  if (set(b)[2] > TOUCH) b = [b[0], b[1], until(b[2], most[2], tip => clear(set([b[0], b[1], tip])), 2 * RAD)];
  return set(b);
}

/** The hand round a ball: { centre, turns, gaps: how far each finger's parts are from it }, or null for a hand without a palm.
 *  at: the ball's middle where it does not lie on the palm; the thumb stays as it is in the shape then */
function holding(h, shape, radius, far = PALM, at = null) {
  if (!h.skin.palm.length) return null;
  const centre = at || onPalm(h, radius, far), turns = shape.map(q => [...q]), left = [], from = h.skin.mitten ? asOne(shape) : shape;
  for (const row of h.skin.mitten ? [FOUR] : FOUR.map(c => [c])) {
    const finger = row[0], own = THREE.map(k => matrixOf(from[finger * 3 + k])), was = THREE.map(k => bendOf(from[finger * 3 + k]));
    const set = bends => {
      bends.forEach((b, k) => { const q = quaternionOf(mul3(own[k], hinge(b - was[k]))); for (const c of row) turns[c * 3 + k] = q; });
      return gaps(h, turns, finger, centre, radius);
    };
    const bends = was.map((v, k) => Math.max(v, LEAST[k] * RAD));
    const root = Math.min(0, set(bends.map(b => b * 0.05))[0] - 0.003);      // (the skin at its root may lie on the ball already when it is straight)
    const end = close(set, g => g[0] >= root && Math.min(g[1], g[2]) >= 0, bends, MOST.map(v => v * RAD), [0.05, 0.05, 0.04]);
    for (const c of row) left[c] = end;
  }
  if (!at) thumbOn(h, shape, turns, centre, radius);
  return { centre, turns, gaps: left };
}
/** the thumb turned at its root towards the ball, then its own joints as far as that brings the tip nearer; the thick skin at its root gives a little */
function thumbOn(h, shape, turns, centre, radius) {
  const own = THREE.map(k => matrixOf(shape[k])), now = pose(h, shape, 0), root = now.places[0];
  const tip = sub(add(now.places[2], times(apply3(now.turned[2], sub(h.places[2], h.places[1])), 0.8)), root), axis = unit(cross(tip, sub(centre, root)));
  const soft = -0.035 * h.long, clear = g => g[0] >= soft && g[1] >= soft / 3 && g[2] >= 0;
  const set = (a, b) => {
    turns[0] = quaternionOf(mul3(about(axis, a), own[0]));
    turns[1] = quaternionOf(mul3(own[1], hinge(b)));
    turns[2] = quaternionOf(mul3(own[2], hinge(b * 0.8)));
    return gaps(h, turns, 0, centre, radius);
  };
  const a = until(-45 * RAD, 60 * RAD, v => clear(set(v, 0)), 3 * RAD);
  let b = 0, least = set(a, 0)[2];
  if (least > TOUCH) for (let t = 3 * RAD; t <= 45 * RAD; t += 3 * RAD) {
    const g = set(a, t);
    if (!clear(g) || g[2] >= least) break;
    least = g[2];
    b = t;
  }
  set(a, b);
}

module.exports = { BALL, PALM, palmGap, onPalm, close, holding };
