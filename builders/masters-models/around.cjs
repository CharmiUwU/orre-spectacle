'use strict';
// Fingers round a thing that is no ball: a bar in the fist, a flat thing with its lower edge in the bent fingers, a sheet between fingers and thumb, and
// what the file has in the palm already. Every finger closes until its skin touches.
const { mul3, RAD, Z, sub, unit, clamp, about, matrixOf, quaternionOf, between, gapTo, until } = require('./geometry.cjs');
const { FOUR, THREE, hinge, bendOf, pose, moved } = require('./hand.cjs');
const { limited } = require('./fist.cjs');
const { close } = require('./grasp.cjs');
const { shapes } = require('./kit.cjs');

const LEAST = [40, 60, 40], MOST = [85, 105, 75];                       // how far the joints of a finger are closed at least and at most, in degrees
const flatOf = p => [p[0], p[1], 0];

/** How far each of the three parts of a finger's skin is from places with a radius: discs across the hand (`flat`: seen in the plane of the fingers) or
 *  balls on a surface */
function skinGaps(h, now, finger, places, radius, flat) {
  const seen = new Map(), at = i => {
    if (!seen.has(i)) { const p = moved(h, now, i); seen.set(i, flat ? flatOf(p) : p); }
    return seen.get(i);
  };
  return THREE.map(k => {
    let least = 9;
    for (const triangle of h.skin.fingers[finger * 3 + k]) {
      const [a, b, c] = triangle.map(at), low = THREE.map(i => Math.min(a[i], b[i], c[i]) - 0.15), high = THREE.map(i => Math.max(a[i], b[i], c[i]) + 0.15);
      for (const p of places) {
        if (p[0] < low[0] - radius || p[0] > high[0] + radius || p[1] < low[1] - radius || p[1] > high[1] + radius) continue;
        if (!flat && (p[2] < low[2] || p[2] > high[2])) continue;
        const gap = gapTo(p, a, b, c) - radius;
        if (gap < least) least = gap;
      }
    }
    return least;
  });
}
const outer = gaps => Math.min(gaps[1], gaps[2]);

/** every finger of a shape closed on the places (skinGaps) */
function closed(h, shape, places, radius, flat) {
  const out = shape.map(q => [...q]), most = MOST.map(v => v * RAD);
  for (const c of FOUR) {
    const own = THREE.map(k => matrixOf(shape[c * 3 + k])), was = THREE.map(k => bendOf(shape[c * 3 + k]));
    const set = bends => {
      bends.forEach((b, k) => { out[c * 3 + k] = quaternionOf(mul3(own[k], hinge(b - was[k]))); });
      return skinGaps(h, pose(h, out, c), c, places, radius, flat);
    };
    // (skin that lies on it already stays there)
    const bends = was.map((v, k) => clamp(v, LEAST[k] * RAD, most[k])), open = set(bends.map(b => b * 0.04)).map(gap => Math.min(0, gap - 0.003));
    close(set, gaps => gaps.every((gap, k) => gap >= open[k]), bends, most, [0.04, 0.03, 0.03]);
  }
  return out;
}
/** the thumb from its place opposite the fingers down on them, until it touches them or the thing (skin gives a little) */
function thumbOver(h, shape, places, radius, flat) {
  const out = shape.map(q => [...q]), now = pose(h, out), skin = h.skin.points.flatMap(({ main }, i) => (main >= 3 && main < 12 ? [moved(h, now, i)] : []));
  const set = share => {
    for (const k of THREE) out[k] = between(shapes.grip[k], shapes.fist[k], share);
    const thumb = pose(h, out, 0);
    return Math.min(outer(skinGaps(h, thumb, 0, skin, 0.01, false)), outer(skinGaps(h, thumb, 0, places, radius, flat)));
  };
  set(until(0, 1, share => set(share) >= -0.015 * h.long, 0.05));
  return out;
}

/** where a bar of a radius lies on the palm, at x along the hand */
function barIn(h, x, radius) {
  const near = p => Math.abs(p[2]) < 0.45 * h.long && Math.abs(p[0] - x) < radius + 0.3 * h.long;
  const palm = h.skin.palm.map(t => t.map(i => h.skin.points[i].at)).filter(t => t.some(near)).map(t => t.map(flatOf)),
    gap = y => Math.min(9, ...palm.map(t => gapTo([x, y, 0], ...t))) - radius;
  let y = -radius;
  while (y > -radius - h.long && gap(y) < 0) y -= 0.02;
  return [x, y, 0];
}
/** the hand closed round a bar */
function fist(h, at, radius) {
  return thumbOver(h, closed(h, limited(h.shares, shapes.fist), [at], radius, true), [at], radius, true);
}
/** a flat thing under the palm: the fingers bent round its lower edge at x, the thumb flat beside them */
function hook(h, x, y, radius) {
  const half = Math.max(radius, 0.03), places = [];
  for (let at = x - half; at > 0.2 * h.long; at -= Math.max(half, 0.05)) places.push([at, y, 0]);
  const shape = closed(h, limited(h.shares, shapes.fist), places, half, true);
  for (const k of THREE) shape[k] = shapes.open[k];
  const now = pose(h, shape, 0), line = sub(now.places[2], now.places[0]), axis = unit([-line[2], 0, line[0]]), own = matrixOf(shape[0]);
  for (let angle = 0; angle < 70; angle += 3) {
    shape[0] = quaternionOf(mul3(about(axis, angle * RAD), own));
    if (outer(skinGaps(h, pose(h, shape, 0), 0, places, half, true)) >= 0) break;
  }
  return shape;
}
/** a sheet that hangs from the hand: straight fingers behind it, the thumb before it */
function pinch(h, cloud) {
  const places = cloud.filter(p => p[0] < 2.2 * h.long && Math.abs(p[2]) < 0.7 * h.long), shape = shapes.open.map(q => [...q]);
  for (const c of FOUR) {
    const set = t => {
      for (const k of THREE) shape[c * 3 + k] = quaternionOf(mul3(matrixOf(shapes.open[c * 3 + k]), about(Z, -[0.5, 0.3, 0.2][k] * t)));
      return Math.min(...skinGaps(h, pose(h, shape, c), c, places, 0.03 * h.long, false));
    };
    set(until(-0.6, 1.2, t => set(t) >= 0, 0.03));
  }
  // (the line about which its tip comes up to the sheet)
  const own = THREE.map(k => matrixOf(shapes.grip[k])), now = pose(h, shapes.grip, 0), tip = sub(now.places[2], now.places[0]),
    axis = unit([-tip[2], 0, tip[0]]);
  const set = angle => {
    shape[0] = quaternionOf(mul3(about(axis, angle), own[0]));
    shape[1] = quaternionOf(own[1]);
    shape[2] = quaternionOf(own[2]);
    return outer(skinGaps(h, pose(h, shape, 0), 0, places, 0.012, false));
  };
  set(until(-50 * RAD, 50 * RAD, angle => set(angle) >= 0, 2 * RAD));
  return shape;
}
/** a thing the file has in the palm already, whatever its form */
function around(h, cloud) {
  const places = cloud.filter(p => Math.hypot(...p) < 2.6 * h.long);
  return thumbOver(h, closed(h, shapes.grip, places, 0.012, false), places, 0.012, false);
}

module.exports = { barIn, fist, hook, pinch, around };
