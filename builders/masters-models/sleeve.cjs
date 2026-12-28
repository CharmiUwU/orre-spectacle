'use strict';
// Hands in sleeves. A sleeve longer than the arm is closed round the hand: the fingers lie in it as far straightened as its cloth needs, and a ball lies before
// it in the finger tips or on the cloth. A cuff that reaches over the root of the thumb keeps the thumb inside.
const { mul3, apply3, RAD, Y, Z, add, sub, times, dot, size, unit, about, matrixOf, quaternionOf, between, gapTo, through, until } = require('./geometry.cjs');
const { FOUR, THREE, pose, moved, gaps } = require('./hand.cjs');
const { STRAIGHT } = require('./fist.cjs');
const { palmGap, onPalm, holding } = require('./grasp.cjs');
const { shapes } = require('./kit.cjs');

const TURNED = 75 * RAD;                                                // a hand that bends further than this in its sleeve bends as far as it likes
const FINGERS = [0, 1, 2, 3, 4];
const TENTHS = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10];
// how far a finger is straightened (share), and how the thumb is laid to the fingers (degrees about two axes), the least change first
const STRAIGHTER = [0, 0.15, 0.3, 0.45, 0.6, 0.75, 0.9, 1].map(share => [share, 0]);
const THUMB = TENTHS.slice(0, 10).flatMap(a => [0, 12, 24, -12].map(b => [6 * a, b])).sort((a, b) => a[0] + Math.abs(a[1]) / 2 - b[0] - Math.abs(b[1]) / 2);

/** For each side the way out of the palm, as long as the cloth of a closed sleeve lies further out there than a hand's own skin; nothing for all other hands.
 *  things: which joints belong to something the hands carry */
function closedSleeves(body, things) {
  return body.sides.map(({ side, hand, fore }) => {
    const wrist = body.at(hand), root = body.find(`${side}FingerB0`), axis = unit(sub(wrist, body.at(fore))), down = [0, -1, 0];
    let out = unit(sub(down, times(axis, dot(down, axis))));            // (the palms look down in the file)
    if (out[1] > 0) out = times(out, -1);
    // (without fingers no hand is there to be seen: all of it is sleeve)
    const below = body.below([fore, hand]),
      sleeve = body.names.map((name, j) => below[j] && !things[j] && !/Finger/.test(name) && !(root >= 0 && /Hand/.test(name)));
    const cloth = body.triangles.map(t => t.map(i => body.points[i])).filter(t => t.every(p => sleeve[p.joint])).map(t => t.map(p => p.at));
    const around = from => {                                            // how far the cloth lies from a place on the hand's line, to both sides
      const reach = [0, 0];
      for (const triangle of cloth) {
        const t = through(from, out, triangle), far = Math.abs(t);
        if (t !== null && far < 1.6) reach[t > 0 ? 0 : 1] = Math.max(reach[t > 0 ? 0 : 1], far);
      }
      return reach;
    };
    const [front, back] = around(wrist.map((v, k) => v + axis[k] * 0.45));
    if (!(front > 0.35 && back > 0.3)) return [0, 0, 0];
    if (root >= 0) {                                                    // (one that ends before the roots of the fingers leaves them free)
      const long = size(sub(body.at(root), wrist));
      if (![0.85, 0.95, 1.05].some(share => around(wrist.map((v, k) => v + axis[k] * long * share)).every(far => far > 0.1))) return [0, 0, 0];
    }
    return times(out, front - 0.2);
  });
}

/** how far out cloth lies on the way from the middle of the hand straight to a place at a distance `far` from it, one triangle after the other */
function* layers(triangles, p, far) {
  const way = [0, p[1] / far, p[2] / far];
  for (const triangle of triangles) {
    const [a, b, c] = triangle;
    if (Math.min(a[0], b[0], c[0]) > p[0] || Math.max(a[0], b[0], c[0]) < p[0]) continue;
    const t = through([p[0], 0, 0], way, triangle);
    if (t > 0) yield t;
  }
}
/** how far a place has come out through the cloth */
function outside(triangles, p) {
  const far = Math.hypot(p[1], p[2]);
  let most = 0;
  if (far >= 1e-3) for (const t of layers(triangles, p, far)) if (t < far) most = Math.max(most, far - t);
  return most;
}
/** how many places of a finger's skin lie outside of the cloth or less than a little under it */
function showing(h, finger, shape) {
  const now = pose(h, shape, finger), room = (finger ? 0.01 : 0.05) * h.long;
  const close = p => {
    const far = Math.hypot(p[1], p[2]);
    if (far >= 1e-3) for (const t of layers(h.sleeve, p, far)) if (t < far + room) return true;
    return false;
  };
  return h.own[finger].reduce((sum, i) => sum + (close(moved(h, now, i)) ? 1 : 0), 0);
}

/** The hand inside a closed sleeve. Gives it `sleeve`: its triangles in the hand's axes, `rim`: where it ends on the palm's side, `fixed`: the shape the
 *  hand keeps in it, `stiff`: how far it bends against the forearm before it comes through (0: as far as it likes) */
function inSleeve(h, body, fore) {
  const below = body.below([fore, h.hand]), on = body.names.map((name, j) => below[j] && !/Finger|Hand/.test(name)), withHand = body.below([h.hand]);
  const all = body.triangles.filter(t => t.every(i => on[body.points[i].joint])), axes = list => list.map(t => t.map(i => h.into(body.points[i].at)));
  h.own = FINGERS.map(c => [...new Set(THREE.flatMap(k => h.skin.fingers[c * 3 + k].flat()))]);
  h.sleeve = axes(all);
  h.rim = Math.max(0, ...h.sleeve.flat().filter(p => p[1] < 0 && Math.abs(p[2]) < 0.4 * h.long).map(p => p[0]));
  const rest = shapes[`rest${h.side}`], shape = rest.map(q => [...q]);
  for (const c of FINGERS) {
    let best = null;
    for (const [a, b] of c ? STRAIGHTER : THUMB) {
      for (const k of THREE) {
        const turned = () => quaternionOf(mul3(about(Z, b * RAD), mul3(about(Y, a * RAD), matrixOf(rest[0]))));
        shape[c * 3 + k] = c ? between(rest[c * 3 + k], STRAIGHT, a) : k ? rest[k] : turned();
      }
      const count = showing(h, c, shape);
      if (!best || count < best[0] * 0.8) best = [count, shape.slice(c * 3, c * 3 + 3)];
      if (!count) break;
    }
    shape.splice(c * 3, 3, ...best[1]);
  }
  h.fixed = shape;
  // (what hangs on the hand itself turns with it)
  const still = axes(all.filter(t => !t.some(i => withHand[body.points[i].joint]))), now = pose(h, shape);
  const skin = h.skin.points.flatMap((p, i) => (p.at[0] > 0.3 * h.long ? [moved(h, now, i)] : []));
  const deep = (axis, angle) => { const turn = about(axis, angle); return skin.reduce((most, p) => Math.max(most, outside(still, apply3(turn, p))), 0); };
  const most = deep(Z, 0) + 0.03 * h.long;
  const far = Math.min(...[Z, Y].flatMap(axis => [1, -1].map(way => until(0, TURNED, angle => deep(axis, angle * way) <= most, 4 * RAD))));
  h.stiff = far < TURNED ? Math.max(far, 1 * RAD) : 0;
}

/** The ball before a closed sleeve, in the fingers that come out of it, as far out as it takes to lie clear of the cloth (the thumb stays inside, and so
 *  does a finger that is too short), or null where they do not come out far enough. A ball wider than the hand is long lies on the cloth, or on the fingers
 *  as they are if that is nearer. */
function atRim(h, radius, far, cloth) {
  if (!h.rim) return null;
  const flat = h.fixed.map((q, i) => (i < 3 ? q : STRAIGHT)), now = pose(h, flat);
  const long = Math.max(...[2, 3].map(c => now.places[c * 3 + 2][0] * 1.8 - now.places[c * 3 + 1][0] * 0.8));
  if (long - h.rim < 0.4 * h.long) return null;
  const z = 0.11 * h.places[3][2], least = (shape, c, at) => Math.min(...gaps(h, shape, c, at, radius));
  // a finger as it is in the sleeve, straighter where the ball would be in its way
  const stretched = (c, at) => {
    const own = tenth => h.fixed.slice(c * 3, c * 3 + 3).map(q => between(q, STRAIGHT, tenth / 10));
    const free = tenth => { const all = h.fixed.slice(); all.splice(c * 3, 3, ...own(tenth)); return least(all, c, at) >= 0; };
    return own(TENTHS.find(tenth => tenth === 10 || free(tenth)));
  };
  if (2 * radius > 1.9 * h.long) {
    const at = [far * h.places[6][0], -radius, z];
    while (at[1] > -radius - cloth && (palmGap(h, at, radius, 0.3 * h.long) < 0 || FOUR.some(c => least(h.fixed, c, at) < 0))) at[1] -= 0.01;
    return { centre: at, turns: [...h.fixed.slice(0, 3), ...FOUR.flatMap(c => stretched(c, at))] };
  }
  const below = x => {                                                  // under the straight fingers
    let y = -radius;
    while (y > -radius - 1 && FOUR.some(c => least(flat, c, [x, y, z]) < 0.02)) y -= 0.02;
    return [x, y, z];
  };
  let at = below((h.rim + long) / 2);
  while (!h.sleeve.every(([a, b, c]) => gapTo(at, a, b, c) >= radius) && at[0] < long - 0.1 * h.long) at = below(at[0] + 0.02);
  const { turns, gaps: left } = holding(h, shapes.grip.map((q, i) => (i < 3 ? h.fixed[i] : q)), radius, 0, at);
  for (const c of FOUR) {
    // one that touches the ball opens as far as the cloth needs it; one that does not stays as it is in the sleeve
    const own = turns.slice(c * 3, c * 3 + 3), most = showing(h, c, h.fixed),
      set = list => { turns.splice(c * 3, 3, ...list); return showing(h, c, turns) <= most; };
    if (Math.min(...left[c]) > 0.06 * h.long) set(stretched(c, at));
    else TENTHS.some(tenth => set(own.map((q, k) => between(q, h.fixed[c * 3 + k], tenth / 10))));
  }
  return { centre: at, turns };
}
/** the ball on a closed sleeve: before it in the finger tips, or on its cloth, the hand as it is */
function onSleeve(h, radius, far, cloth) {
  return atRim(h, radius, far, cloth) || (h.skin.palm.length ? { centre: onPalm(h, radius, far, cloth), turns: h.fixed } : null);
}
/** where a ball lies on a hand that is all sleeve, from the hand's joint at rest: for a radius */
const onCloth = (body, { hand, fore }, palm) => radius => add(times(unit(sub(body.at(hand), body.at(fore))), 0.45), times(unit(palm), size(palm) + radius));

/** the cuff of a sleeve that reaches over the root of the thumb: its triangles in the hand's axes, or null */
function cuffOf(h, body, fore) {
  const below = body.below([fore]), withHand = body.below([h.hand]);
  const own = body.triangles.map(t => t.map(i => body.points[i])).filter(t => t.every(({ joint }) => below[joint] && !withHand[joint]));
  const triangles = own.map(t => t.map(p => h.into(p.at)));
  const over = triangles.filter(t => Math.max(t[0][0], t[1][0], t[2][0]) > 0.05 * h.long);
  return over.length > 7 ? over : null;
}
/** A shape's thumb under such a cuff: it turns as far as its skin stays inside, or comes no further through the cloth than in the file and at rest. null:
 *  the cuff has a hole there */
function inCuff(h, cuff, shape) {
  const ball = [...new Set(THREE.flatMap(k => h.skin.fingers[k].flat()).concat(h.skin.palm.flat()))].filter(i => h.skin.points[i].weights.some(([k]) => k < 3));
  const rest = shapes[`rest${h.side}`][0], thumb = q => [q, ...shape.slice(1)];
  const out = q => { const now = pose(h, thumb(q), 0); return Math.max(...ball.map(i => outside(cuff, moved(h, now, i)))) / h.long; };
  if (out(STRAIGHT) > 0.1) return null;
  const most = Math.max(out(STRAIGHT), Math.min(out(rest), 0.08)) + 0.03,
    towards = (a, b) => between(a, b, until(0, 1, t => out(between(a, b, t)) <= most, 0.1));
  return out(shape[0]) <= most ? shape : thumb(towards(towards(STRAIGHT, rest), shape[0]));
}

module.exports = { closedSleeves, inSleeve, onSleeve, onCloth, cuffOf, inCuff };
