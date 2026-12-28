'use strict';
// Vectors of three numbers, and turns: nine numbers column by column, or quaternions x y z w.
const { mul3, transpose3, apply3, turnBetween, rotationOf, eulerOf } = require('./kit.cjs').script('hero-retarget');

const RAD = Math.PI / 180;
const I3 = [1, 0, 0, 0, 1, 0, 0, 0, 1];
const X = [1, 0, 0], Y = [0, 1, 0], Z = [0, 0, 1];

const add = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
const sub = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const times = (v, k) => [v[0] * k, v[1] * k, v[2] * k];
const dot = (a, b) => a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
const cross = (a, b) => [a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]];
const size = v => Math.hypot(v[0], v[1], v[2]);
const unit = v => { const l = size(v) || 1; return [v[0] / l, v[1] / l, v[2] / l]; };
const mean = points => points.reduce((sum, p) => add(sum, p), [0, 0, 0]).map(v => v / points.length);
const clamp = (v, low, high) => Math.max(low, Math.min(high, v));
const smooth = t => { t = clamp(t, 0, 1); return t * t * (3 - 2 * t); };
const median = list => list.sort((a, b) => a - b)[list.length >> 1];
const placeOf = m => [m[12], m[13], m[14]];
/** the least and the greatest of a list of points along each axis */
const bounds = points => [0, 1, 2].map(k => [Math.min(...points.map(p => p[k])), Math.max(...points.map(p => p[k]))]);

/** a turn about an axis of length 1 */
function about([x, y, z], angle) {
  const c = Math.cos(angle), s = Math.sin(angle), k = 1 - c;
  return [
    c + x * x * k, y * x * k + z * s, z * x * k - y * s,
    x * y * k - z * s, c + y * y * k, z * y * k + x * s,
    x * z * k + y * s, y * z * k - x * s, c + z * z * k];
}
/** [axis, angle] of a turn */
function axisAngle(r) {
  const angle = Math.acos(Math.max(-1, Math.min(1, (r[0] + r[4] + r[8] - 1) / 2)));
  return angle < 1e-5 ? [X, 0] : [unit([r[5] - r[7], r[6] - r[2], r[1] - r[3]]), angle];
}
/** a share of a turn, about the same axis */
const part = (r, share) => { const [axis, angle] = axisAngle(r); return about(axis, angle * share); };
/** a turn given as its axis times its angle */
const turnOf = v => { const l = size(v); return l > 1e-4 ? about(times(v, 1 / l), l) : I3; };

const matrixOf = ([x, y, z, w]) => [
  1 - 2 * (y * y + z * z), 2 * (x * y + z * w), 2 * (x * z - y * w),
  2 * (x * y - z * w), 1 - 2 * (x * x + z * z), 2 * (y * z + x * w),
  2 * (x * z + y * w), 2 * (y * z - x * w), 1 - 2 * (x * x + y * y)];
function quaternionOf(m) {
  const t = m[0] + m[4] + m[8];
  let q;
  if (t > 0) q = [m[5] - m[7], m[6] - m[2], m[1] - m[3], 1 + t];
  else if (m[0] > m[4] && m[0] > m[8]) q = [1 + 2 * m[0] - t, m[3] + m[1], m[6] + m[2], m[5] - m[7]];
  else if (m[4] > m[8]) q = [m[3] + m[1], 1 + 2 * m[4] - t, m[7] + m[5], m[6] - m[2]];
  else q = [m[6] + m[2], m[7] + m[5], 1 + 2 * m[8] - t, m[1] - m[3]];
  const l = Math.hypot(...q) * (q[3] < 0 ? -1 : 1);
  return q.map(v => v / l);
}
/** a quaternion on the way from a (0) to b (1) */
function between(a, b, t) {
  const same = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3] < 0 ? -1 : 1;
  const q = a.map((v, k) => v * (1 - t) + same * b[k] * t), l = Math.hypot(...q);
  return q.map(v => v / l);
}

/** how far a point is from a triangle */
function gapTo(p, a, b, c) {
  const ab = sub(b, a), ac = sub(c, a), ap = sub(p, a), d1 = dot(ab, ap), d2 = dot(ac, ap);
  if (d1 <= 0 && d2 <= 0) return size(ap);
  const bp = sub(p, b), d3 = dot(ab, bp), d4 = dot(ac, bp);
  if (d3 >= 0 && d4 <= d3) return size(bp);
  const vc = d1 * d4 - d3 * d2;
  if (vc <= 0 && d1 >= 0 && d3 <= 0) return size(sub(ap, times(ab, d1 / (d1 - d3))));
  const cp = sub(p, c), d5 = dot(ab, cp), d6 = dot(ac, cp);
  if (d6 >= 0 && d5 <= d6) return size(cp);
  const vb = d5 * d2 - d1 * d6;
  if (vb <= 0 && d2 >= 0 && d6 <= 0) return size(sub(ap, times(ac, d2 / (d2 - d6))));
  const va = d3 * d6 - d5 * d4;
  if (va <= 0 && d4 - d3 >= 0 && d5 - d6 >= 0) return size(sub(bp, times(sub(c, b), (d4 - d3) / (d4 - d3 + d5 - d6))));
  const n = 1 / (va + vb + vc);
  return size(sub(ap, add(times(ab, vb * n), times(ac, vc * n))));
}
/** where a line from `from` along `way` goes through a triangle: how far along it, or null */
function through(from, way, [a, b, c]) {
  const u = sub(b, a), v = sub(c, a), g = cross(way, v), det = dot(u, g);
  if (Math.abs(det) < 1e-9) return null;
  const w = sub(from, a), x = dot(w, g) / det, n = cross(w, u), y = dot(way, n) / det;
  return x < 0 || y < 0 || x + y > 1 ? null : dot(v, n) / det;
}
/** the furthest a value goes from a to b before `free` is no longer true: in steps, then halved */
function until(a, b, free, step) {
  const way = Math.sign(b - a);
  let last = a;
  if (!way || !free(a)) return a;
  for (let v = a + way * step; way * (b - v) > -1e-9; v += way * step) {
    if (!free(v)) {
      let low = last, high = v;
      for (let i = 0; i < 9; i++) { const m = (low + high) / 2; if (free(m)) low = m; else high = m; }
      return low;
    }
    last = v;
  }
  return b;
}

module.exports = {
  mul3, transpose3, apply3, turnBetween, rotationOf, eulerOf, RAD, I3, X, Y, Z,
  add, sub, times, dot, cross, size, unit, mean, clamp, smooth, median, placeOf, bounds,
  about, axisAngle, part, turnOf, matrixOf, quaternionOf, between, gapTo, through, until };
