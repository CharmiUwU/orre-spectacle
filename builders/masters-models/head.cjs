'use strict';
// The head as hands, arms and balls have to keep out of it: how far it stands out from its middle, in directions from the top down and from the front to
// the left.
const { transpose3, apply3, sub, times, dot, size, median, bounds } = require('./geometry.cjs');

const HIGH = 8, ROUND = 16;                                             // directions for a ball that is held beside the head
const TALL = 16, WIDE = 32;                                             // finer ones, for a hand or an arm

/** The joint the head turns with, what hangs on it and its own points. Where a mask covers all of the head and hangs on the neck, that is the head. */
function headJoint(body) {
  const own = body.find('Head'), points = body.points.filter(p => p.joint === own).map(p => p.at);
  if (points.length >= 20) return { joint: own, on: body.below([own]), points };
  const joint = body.find('Neck'), on = body.below([joint]);
  on[joint] = false;
  const all = body.points.filter(p => on[p.joint]).map(p => p.at);
  return all.length < 20 ? null : { joint, on, points: all };
}
/** the middle of a head's points, and how far most of them are from it */
function middleOf(points) {
  const middle = bounds(points).map(([low, high]) => (low + high) / 2);
  return [middle, median(points.map(p => size(sub(p, middle))))];
}

/** How far the head stands out, hat, ears and hair as well where they are beside or above it (what hangs lower gives way): { joint, at: its middle from the
 *  joint, reach }, or null */
function headOf(body) {
  const head = headJoint(body);
  if (!head) return null;
  const { joint, on, points } = head, [middle, usual] = middleOf(points), reach = [];
  const above = body.points.filter(p => p.joint !== joint && on[p.joint] && p.at[1] > middle[1] - usual * 0.5).map(p => p.at);
  const all = [...points, ...above].map(p => sub(p, middle));
  for (let i = 0; i < HIGH; i++) for (let k = 0; k < ROUND; k++) {
    const a = (i + 0.5) / HIGH * Math.PI, b = k / ROUND * 2 * Math.PI, way = [Math.sin(a) * Math.sin(b), Math.cos(a), Math.sin(a) * Math.cos(b)];
    let most = 0;
    for (const p of all) { const far = dot(p, way); if (far > most && far > 0.94 * size(p)) most = far; }
    reach.push(Math.min(most, usual * 1.9));
  }
  return { joint, at: sub(middle, body.at(joint)), reach };
}

/** The bare head with all that lies close around it (jaw and lips have joints of their own, so has a fringe), without brims, spikes and loose strands:
 *  { joint, at, usual, reach, left: the side its left is on }, or null where some direction has nothing */
function skullOf(body) {
  const head = headJoint(body);
  if (!head) return null;
  const { joint, on } = head, spot = body.at(joint), [low, high] = bounds(head.points)[2];
  // a great ball of hair on the head's own joint, its middle far behind: what lies around the face is the head, and the arms go through the rest as through
  // other hair
  const points = (low + high) / 2 < spot[2] - 1.5 ? head.points.filter(p => size(sub(p, [spot[0], spot[1] + 1.3, spot[2] + 0.2])) < 2.6) : head.points;
  const [middle, usual] = middleOf(points), far = new Map(), reach = Array(TALL * WIDE).fill(0);
  for (const { joint: j, at } of body.points) {
    if (!far.has(j)) far.set(j, []);
    far.get(j).push(size(sub(at, middle)));
  }
  const near = new Set([...far].filter(([j, all]) => on[j] && (j === joint || median(all) < usual * 1.35)).map(([j]) => j));
  const put = p => {
    const v = sub(p, middle), l = size(v);
    if (l > usual * 1.4 || l < 0.05) return;
    const i = Math.min(TALL - 1, Math.floor(Math.acos(Math.max(-1, Math.min(1, v[1] / l))) / Math.PI * TALL));
    const k = Math.round(Math.atan2(v[0], v[2]) / (2 * Math.PI) * WIDE + WIDE) % WIDE;
    reach[i * WIDE + k] = Math.max(reach[i * WIDE + k], l);
  };
  for (const triangle of body.triangles) {
    const own = triangle.map(i => body.points[i]);
    if (!own.every(p => near.has(p.joint))) continue;
    const [a, b, c] = own.map(p => p.at), n = Math.min(24, Math.ceil(Math.max(size(sub(b, a)), size(sub(c, a)), size(sub(c, b))) / 0.1));
    for (let x = 0; x <= n; x++) for (let y = 0; x + y <= n; y++) put(a.map((v, k) => v + (b[k] - v) * x / n + (c[k] - v) * y / n));
  }
  fillHoles(reach);
  if (reach.some(v => !v)) return null;
  return { joint, at: sub(middle, spot), usual, reach, left: body.at(body.sides[0].arm)[0] < middle[0] ? -1 : 1 };
}
/** directions without a point take the mean of those beside them */
function fillHoles(reach) {
  for (let turn = 0; turn < TALL && reach.some(v => !v); turn++) {
    const was = reach.slice();
    for (let i = 0; i < TALL; i++) for (let k = 0; k < WIDE; k++) {
      if (was[i * WIDE + k]) continue;
      const beside = [[i, k + 1], [i, k + WIDE - 1], [i - 1, k], [i + 1, k]].filter(([u]) => u >= 0 && u < TALL);
      const near = beside.map(([u, w]) => was[u * WIDE + w % WIDE]).filter(Boolean);
      if (near.length) reach[i * WIDE + k] = near.reduce((a, b) => a + b) / near.length;
    }
  }
}
/** how deep a place is in the head as the joints are now (below 0: outside), the way straight out, and how much that way counts: nothing in the very middle */
function inSkull(skull, { turned, placed }, p) {
  const v = sub(apply3(transpose3(turned[skull.joint]), sub(p, placed[skull.joint])), skull.at), l = Math.max(1e-6, size(v));
  const g = Math.max(0, Math.min(TALL - 1.001, Math.acos(Math.max(-1, Math.min(1, v[1] / l))) / Math.PI * TALL - 0.5)),
    h = (Math.atan2(v[0], v[2]) / (2 * Math.PI) + 1) * WIDE;
  const i = Math.floor(g), k = Math.floor(h), a = g - i, b = h - k,
    row = q => skull.reach[q * WIDE + k % WIDE] * (1 - b) + skull.reach[q * WIDE + (k + 1) % WIDE] * b;
  return [row(i) * (1 - a) + row(i + 1) * a - l, apply3(turned[skull.joint], times(v, 1 / l)), Math.min(1, l / skull.usual)];
}

module.exports = { HIGH, ROUND, TALL, WIDE, headOf, skullOf, inSkull };
