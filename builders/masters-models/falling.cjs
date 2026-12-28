'use strict';
// Everything that hangs, on the body as it is in one picture.
const { mul3, transpose3, apply3, turnBetween, I3, Y, add, sub, times, size, unit, clamp, about, axisAngle, part } = require('./geometry.cjs');
const { LIMBS, FROM_ABOVE, limbAt, nearest } = require('./hanging.cjs');
const { FLOOR, pulled, coverTurn } = require('./cover.cjs');
const { layCloth } = require('./lay.cjs');

/** straight down, a little away from the body */
function downFrom(at, middle) {
  const x = at[0] - middle[0], z = at[2] - middle[2], l = Math.hypot(x, z);
  return l > 0.3 ? unit([0.12 * x / l, -1, 0.12 * z / l]) : [0, -1, 0];
}

/** All of it placed: first each strip by itself, then once more, now that every strip's own way is known, and skirts and coats laid over the legs at once.
 *  Gives that cloth, or null */
function fall(model, pose, picture) {
  const { body, loose, falls, cloth } = model, { turned, placed } = pose, headings = { upper: picture.heading('Spine1'), lower: picture.heading('Hips') },
    pushed = [], lifted = [];
  const all = (pull, laid) => {
    for (const j of falls) {
      const above = body.parents[j], own = mul3(turned[above], body.local[j]), still = laid && laid.turned[j];
      placed[j] = pose.on(above, body.offset[j]);
      turned[j] = own;
      if (still) {
        turned[j] = still;
        pushed[j] = I3;
        placed[j] = add(placed[j], laid.moved[j]);
      } else if (loose[j]) {
        const strip = stripAt(model, pose, j, own, pushed[above], headings, pull && pull[j]);
        turned[j] = strip.turn;
        pushed[j] = strip.pushed;
        if (!pull) lifted[j] = strip.lifted;
      }
    }
    return laid;
  };
  all(null, null);
  return all(pulled(loose, lifted), cloth && layCloth(cloth, turned, placed, headings.lower));
}
/** One joint that hangs, kept out of arms, trunk and legs and above the floor: { turn, pushed: how far that pushed it, lifted: how far it is from the way
 *  it hangs }. own: its turn when it only goes along, before: how far the joint above was pushed, pull: what the strips beside it do (cover.cjs) */
function stripAt({ body, loose, legs }, pose, j, own, before, headings, pull) {
  const h = loose[j], { next, top, room, share, swing, most, points } = h, { placed } = pose,
    heading = /Hips|Thigh|Leg|Spine0/.test(top) ? headings.lower : headings.upper;
  const from = placed[j], hips = placed[body.hips], arm = body.offset[next], endOf = turn => apply3(turn, arm).map((v, k) => v + from[k]);
  const down = swing ? turnBetween(unit(apply3(mul3(own, transpose3(body.turns[j])), swing)), downFrom(from, hips))
    : mul3(mul3(about(Y, heading), body.turns[j]), transpose3(own));
  const hung = mul3(part(down, share), own), free = before ? mul3(part(before, points ? 0.3 : 0.6), hung) : hung;      // (cloth over a knee drops behind it)
  let turn = free;
  if (pull) { const angle = size(pull); turn = mul3(about(pull.map(v => v / angle), angle), hung); }
  for (let round = 0; round < 3; round++) for (const [a, b] of LIMBS) {
    // (its own points do that below; coats hang at the knees themselves)
    if ((points && /Thigh|Leg/.test(a)) || (b === 'Knees' && !FROM_ABOVE.test(top))) continue;
    const end = endOf(turn), at = name => placed[body.find(name)], [far, along, off] = nearest(from, end, limbAt(a, at), limbAt(b, at));
    if (far >= room[a] || far < 1e-4 || along < 0.3) continue;
    let out = off.map(v => v / far);
    // (hair and what hangs from the trunk goes behind an arm, not out to its side)
    if (/Arm$/.test(a)) out = unit(add(times(out, 0.35), [-Math.sin(heading), 0, -Math.cos(heading)]));
    const gap = Math.min(room[a] - far, 1.2), away = end.map((v, k) => v + out[k] * gap / along);
    turn = mul3(turnBetween(unit(sub(end, from)), unit(sub(away, from))), turn);
  }
  if (points) turn = coverTurn(h, legs, pose, from, turn);
  const push = mul3(turn, transpose3(free)), [, angle] = axisAngle(push);
  if (angle > most) turn = mul3(part(push, most / angle), free);
  if (!points) turn = onFloor(turn, from, endOf(turn), Math.min(FLOOR, body.at(next)[1]), size(arm), hips);
  return { turn, pushed: mul3(turn, transpose3(free)), lifted: mul3(turn, transpose3(hung)) };
}
/** what reaches the floor (or where its end is at rest when that is lower) lies on it, away from the body */
function onFloor(turn, from, tip, floor, long, hips) {
  if (tip[1] >= floor - 0.01 || long <= 1e-3) return turn;
  const line = unit(sub(tip, from)), down = clamp((floor - from[1]) / long, -1, 1), out = Math.sqrt(1 - down * down), away = downFrom(from, hips);
  const x = line[0] + 2 * away[0], z = line[2] + 2 * away[2], l = Math.hypot(x, z);
  return l > 1e-3 ? mul3(turnBetween(line, [x / l * out, down, z / l * out]), turn) : turn;
}

module.exports = { fall };
