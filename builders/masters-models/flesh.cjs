'use strict';
// How thick the model's own legs, trunk and arms are, with the clothes on them: hands, arms and things that are carried stay out of it.
const { transpose3, apply3, Y, sub, times, dot, cross, size, unit, median, mean, about } = require('./geometry.cjs');
const { inSkull } = require('./head.cjs');

const BONES = [['LThigh', 'LLeg'], ['LLeg', 'LFoot'], ['RThigh', 'RLeg'], ['RLeg', 'RFoot'], ['Hips', 'Spine1'], ['Spine1', 'Neck']];
const ALONG = 8, AROUND = 16;                                           // steps along each bone and around it
const PLACES = [-0.4, -0.2, 0, 1 / 3, 2 / 3];                           // places on an arm: up from the elbow (below 0), the elbow, down the forearm
// A bag, a pouch or a holder for balls worn at the side, where a resting hand hangs (not the strap over the shoulder): a hand would stand in the middle of it.
const BAGS = /bag|pouch|purse|satchel|holster|holder|cube|mball/i;

/** the points of what is worn at the side, close to where the hands hang */
function sideBag(body) {
  const on = body.names.map((_, j) => {
    let bag = false;
    for (let k = j; k > 1; k = body.parents[k]) {
      if (/^(Hips|Spine[01]|[LR]Thigh)$/.test(body.names[k])) return bag;
      if (/^([LR](Shoulder|Arm)|Neck)$/.test(body.names[k])) return false;
      bag = BAGS.test(body.names[k]);
    }
    return false;
  });
  const points = on.flatMap((bag, j) => (bag ? body.flesh.get(j) || [] : [])), out = [];
  if (points.length) for (const { side, arm, fore, hand } of body.sides) {
    const [a, b, c] = [arm, fore, hand].map(j => body.at(j)), middle = body.find(`${side}FingerC0`), palm = middle >= 0 ? size(sub(body.at(middle), c)) : 0.9;
    const long = size(sub(b, a)) + size(sub(c, b)) + palm, hangs = [a[0] + Math.sign(a[0]) * long * 0.24, a[1] - long * 0.97, a[2] + long * 0.08],
      far = p => size(sub(p, hangs)) / palm;
    if (points.filter(p => far(p) < 1.5).length >= 12) out.push(...points.filter(p => far(p) < 3));
  }
  return out;
}

/** For the bones of legs and trunk, for a skirt or coat around the legs and for a bag at the side: how far out their points lie, all around and along the bone.
 *  loose: what hangs, hanging.cjs. { bone, end: its joints' names (no end: a line straight down), a, b: their numbers (-1), line, front, left: its axes, long,
 *  thick: [along][around] } */
function fleshOf(body, loose) {
  const skirt = loose.flatMap((h, j) => (h && !h.swing && /Hips|Spine0|Thigh/.test(h.top) ? body.flesh.get(j) || [] : [])), bag = sideBag(body);
  const ownOf = names => names.flatMap(name => body.flesh.get(body.find(name)) || []);
  const parts = BONES.map(([a, b]) => ({ a, b, own: ownOf(a === 'Hips' ? [a, 'Spine0'] : [a]), near: 0.14 }));
  if (skirt.length > 12) parts.push({ a: 'Hips', own: skirt, near: 0.14 });
  if (bag.length) parts.push({ a: 'Spine1', own: bag, near: 0.07 });
  return parts.map(({ a, b, own, near }) => {
    const from = body.at(body.find(a)), way = b ? sub(body.at(body.find(b)), from) : [0, -from[1], 0], long = size(way), line = unit(way);
    const front = unit(sub([0, 0, 1], times(line, line[2]))), left = cross(line, front);
    const points = own.map(p => {
      const v = sub(p, from), x = dot(v, front), y = dot(v, left);
      return [dot(v, line) / long, Math.atan2(y, x), Math.hypot(x, y)];
    });
    // (each place takes the furthest points near it: cloth is made of large faces)
    const thick = Array.from({ length: ALONG }, (_, s) => Array.from({ length: AROUND }, (_, k) => {
      const at = (s + 0.5) / ALONG, angle = k / AROUND * 2 * Math.PI;
      let most = 0;
      for (const [u, w, far] of points) if (Math.abs(u - at) < near && Math.cos(w - angle) > 0.8) most = Math.max(most, far * Math.cos(w - angle));
      return most;
    }));
    return { bone: a, end: b, a: body.find(a), b: b ? body.find(b) : -1, line, front, left, long, thick };
  });
}
/** how deep a place is inside such a part as the joints are now (below 0: outside, -9: not beside it); heading: which way the hips look */
function depthIn(part, { turned, placed }, p, heading) {
  const v = apply3(transpose3(part.b < 0 ? about(Y, heading) : turned[part.a]), sub(p, placed[part.a])), s = dot(v, part.line) / part.long;
  const end = Math.min(1, 1 + s / 0.15, 1 + (1 - s) / 0.15);            // (fades out past the bone's ends)
  if (end <= 0) return -9;
  const x = dot(v, part.front), y = dot(v, part.left), g = Math.atan2(y, x) / (2 * Math.PI) * AROUND + AROUND, k = Math.floor(g);
  const l = Math.max(0, Math.min(ALONG - 1.001, s * ALONG - 0.5)), i = Math.floor(l), row = r => r[k % AROUND] * (k + 1 - g) + r[(k + 1) % AROUND] * (g - k);
  const thick = (row(part.thick[i]) * (i + 1 - l) + row(part.thick[i + 1]) * (l - i)) * end;
  return thick > 0.01 ? thick - Math.hypot(x, y) : -9;
}

/** a place on an arm, given by the joints at its shoulder, elbow and hand */
const onArm = (arm, fore, hand, t) => fore.map((v, k) => v + ((t < 0 ? arm : hand)[k] - v) * Math.abs(t));
/** how thick the model's own arms are at PLACES (what touches may sink in a little) */
function armsOf(body) {
  return body.sides.map(({ arm, fore, hand }) => {
    const elbow = body.at(fore), own = [[arm, arm], [fore, hand]].map(([bone, end]) => {
      const line = sub(body.at(end), elbow), square = dot(line, line);
      return body.points.filter(p => p.joint === bone).map(p => {
        const v = sub(p.at, elbow), u = dot(v, line) / square;
        return [u, size(sub(v, times(line, u)))];
      });
    });
    return PLACES.map(t => {
      const near = own[t < 0 ? 0 : 1].filter(([u]) => Math.abs(u - Math.abs(t)) < 0.2).map(([, far]) => far);
      return near.length > 3 ? Math.min(1.2, median(near) * 0.7) : 0.25;
    });
  });
}

/** The shortest way out of a part of the body for a place on the arm, near the side `line` where the hero's is (across a broad chest that side alone is the
 *  long way): [direction, how far] */
function wayOut(part, pose, p, heading, thick, line) {
  const bone = part.b < 0 ? [0, -1, 0] : apply3(pose.turned[part.a], part.line), sum = [0, 0, 0];
  let all = 0, long = 0;
  for (const angle of [0, -0.5, 0.5, -1, 1]) {
    const way = angle ? apply3(about(bone, angle), line) : line;
    let far = 3, was = depthIn(part, pose, p, heading) + thick;
    for (let i = 1; i <= 20; i++) {
      const now = depthIn(part, pose, p.map((v, k) => v + way[k] * i * 0.15), heading) + thick;
      if (now < 0) { far = (i - 1 + was / (was - now)) * 0.15; break; }
      was = now;
    }
    const share = Math.exp(-3 * far * (1 + 0.3 * Math.abs(angle)));
    all += share;
    long += share * far;
    for (let k = 0; k < 3; k++) sum[k] += way[k] * share;
  }
  return [unit(sum), long / all];
}

/** The place of a thing in the hand that is furthest inside a leg, the coat, the trunk or the head, and the way out: { at, out }, or null. side 0: out on
 *  the side of the bone the hand is on (what hangs swings aside there), 1 and 2: across bone and thing, over it or under it; out of the head always to the
 *  thing's own side and a little to the front and the hand's side. grip, end: two places of the thing, along it */
function insideOf({ body, flesh, skull, carried }, pose, places, grip, end, side) {
  const { turned, placed } = pose, h = turned[body.hips], heading = Math.atan2(h[6], h[8]);
  let worst = 0.03, hit = null;
  const out = (deep, at, line) => {
    let far = 0.1, was = deep(at);
    while (far < 3) {
      const now = deep(at.map((v, k) => v + line[k] * far));
      if (now < 0) { far -= 0.1 * now / (now - was); break; }
      was = now;
      far += 0.1;
    }
    if (far > worst) { worst = far; hit = { at, out: times(line, far) }; }
  };
  for (const part of flesh) {
    const deep = p => depthIn(part, pose, p, heading) + 0.04, inner = places.filter(p => deep(p) > 0);
    if (!inner.length) continue;
    const bone = part.b < 0 ? [0, -1, 0] : apply3(turned[part.a], part.line), v = sub(grip, placed[part.a]), off = sub(v, times(bone, dot(v, bone)));
    const across = side ? cross(bone, sub(end, grip)) : off, lean = size(across);
    if (lean < 0.05) continue;
    let line = unit(across);
    const flat = Math.hypot(line[0], line[2]);
    if (!side && carried.kind === 'hang' && flat > 0.35) line = [line[0] / flat, 0, line[2] / flat];
    if (side) line = lean < 0.35 ? unit(off) : times(line, (line[1] > 0) === (side === 1) ? 1 : -1);
    for (const at of inner) out(deep, at, line);
  }
  if (skull) {
    const deep = p => inSkull(skull, pose, p)[0] + 0.04, inner = places.filter(p => deep(p) > 0);
    if (inner.length) {
      const r = turned[skull.joint], middle = pose.on(skull.joint, skull.at), own = apply3(r, [skull.left, 0, 0]), front = apply3(r, [0, 0, 1]);
      const line = unit(mean(inner).map((v, k) => v - middle[k] + own[k] * 0.4 + front[k] * 0.3));
      for (const at of inner) out(deep, at, line);
    }
  }
  return hit;
}

module.exports = { PLACES, fleshOf, depthIn, onArm, armsOf, wayOut, insideOf };
