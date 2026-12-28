'use strict';
// How far this model's own fingers close: one that is long or thick would come through the palm in the source's fist, so it takes a smaller share of every
// shape that is nearly a fist.
const { RAD, clamp, between, until } = require('./geometry.cjs');
const { FOUR, bendOf, pose, moved } = require('./hand.cjs');
const { shapes } = require('./kit.cjs');

const STRAIGHT = [0, 0, 0, 1];
const FULL = [120 * RAD, 250 * RAD];                                    // a finger's three bends together: from here on it may touch the palm; a full fist

/** how far the palm's skin stands out at a place of the hand: a function of x and z, undefined where no palm is */
function palmHeights(h) {
  const step = h.long / 14, cells = new Map(), key = (i, k) => i * 1000 + k;
  for (const triangle of h.skin.palm) {
    const [a, b, c] = triangle.map(i => h.skin.points[i].at), det = (b[0] - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (b[2] - a[2]);
    if (Math.abs(det) < 1e-9) continue;
    for (let i = Math.ceil(Math.min(a[0], b[0], c[0]) / step); i * step <= Math.max(a[0], b[0], c[0]); i++) {
      for (let k = Math.ceil(Math.min(a[2], b[2], c[2]) / step); k * step <= Math.max(a[2], b[2], c[2]); k++) {
        const u = ((i * step - a[0]) * (c[2] - a[2]) - (c[0] - a[0]) * (k * step - a[2])) / det;
        const v = ((b[0] - a[0]) * (k * step - a[2]) - (i * step - a[0]) * (b[2] - a[2])) / det;
        if (u < -1e-6 || v < -1e-6 || u + v > 1 + 1e-6) continue;
        const y = a[1] + (b[1] - a[1]) * u + (c[1] - a[1]) * v, now = cells.get(key(i, k));
        if (now === undefined || y < now) cells.set(key(i, k), y);
      }
    }
  }
  return (x, z) => cells.get(key(Math.round(x / step), Math.round(z / step)));
}
/** how deep a finger's two outer bones are in the palm */
function inPalm(h, heights, shape, finger) {
  const now = pose(h, shape, finger);
  let deep = -9;
  for (const k of [1, 2]) for (const i of new Set(h.skin.fingers[finger * 3 + k].flat())) {
    if (h.skin.points[i].main < finger * 3 + 1) continue;
    const p = moved(h, now, i);
    if (p[0] < h.long * 0.25 || p[0] > h.long * 0.92) continue;
    const y = heights(p[0], p[2]);
    if (y !== undefined && p[1] - y > deep) deep = p[1] - y;
  }
  return deep;
}

/** a shape with every finger that closes to a fist held at its own share */
function limited(shares, shape) {
  return shape.map((q, i) => {
    const c = Math.floor(i / 3), share = shares[c];
    if (!c || share >= 1) return q;
    const sum = bendOf(shape[c * 3]) + bendOf(shape[c * 3 + 1]) + bendOf(shape[c * 3 + 2]);
    const part = 1 - (1 - share) * clamp((sum - FULL[0]) / (FULL[1] - FULL[0]), 0, 1);
    return part < 1 ? between(STRAIGHT, q, part) : q;
  });
}
/** each finger's share of a full fist: the most with which its tip stays out of the palm */
function closing(h) {
  if (!h.skin.palm.length) return [1, 1, 1, 1, 1];
  const heights = palmHeights(h), free = (c, share) => inPalm(h, heights, limited(Array(5).fill(share), shapes.fist), c) < 0.02 * h.long / 0.92;
  const own = [1, ...FOUR.map(c => until(0.55, 1, share => free(c, share), 0.05))];
  return h.skin.mitten ? own.map((v, c) => (c ? Math.min(...own) : v)) : own;
}

module.exports = { STRAIGHT, limited, closing };
