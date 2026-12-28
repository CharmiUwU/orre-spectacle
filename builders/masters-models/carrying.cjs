'use strict';
// The thing in the left hand at each picture of a motion. What has a handle hangs straight down from it, a sheet turns between thumb and fingers, a cup
// stays upright; a hand whose bag or cane would go into the floor is lifted; and all of it is kept out of the body.
const { mul3, transpose3, apply3, turnBetween, I3, Y, Z, add, sub, times, dot, cross, size, unit, clamp, about, part, turnOf } = require('./geometry.cjs');
const { bend } = require('./floor.cjs');

const DOWN = [0, -1, 0], NONE = [0, 0, 0];
/** an angle in the half turn to both sides of 0 */
const wrapped = angle => ((angle + 3 * Math.PI) % (2 * Math.PI)) - Math.PI;

/** how the thing is turned in the hand, by the axes of the hand as that is now */
function hangs({ kind, weight }, axes) {
  const down = apply3(transpose3(axes), DOWN);
  // about the handle until its weight is below, then the handle itself gives way a little in the hand
  if (kind === 'hang') {
    const free = clamp((Math.hypot(down[0], down[1]) - 0.15) / 0.35, 0, 1), own = Math.atan2(weight[1], weight[0]), usual = -own;
    const turn = about(Z, usual + wrapped(Math.atan2(down[1], down[0]) - own - usual) * free), way = unit(apply3(turn, weight)),
      off = Math.acos(clamp(dot(way, down), -1, 1));
    return off > 0.01 ? mul3(about(unit(cross(way, down)), Math.min(off * 0.7, 0.35)), turn) : turn;
  }
  if (kind === 'sheet') {
    const free = clamp((Math.hypot(down[0], down[2]) - 0.15) / 0.35, 0, 1);
    return about(Y, clamp(wrapped(Math.atan2(down[0], down[2]) - Math.atan2(weight[0], weight[2])), -1, 1) * free);
  }
  return kind === 'cup' ? turnBetween(unit(weight), down) : I3;
}
/** the thing in the hand as the joints are now: a place of it in the world, and the turn of what lies on it; more: a turn about the grip on top of that */
function lie(thing, { turned, placed }, more = null) {
  const axes = mul3(turned[thing.hand], thing.h.axes), own = hangs(thing, axes), inside = more ? mul3(transpose3(axes), mul3(more, mul3(axes, own))) : own;
  return { put: v => add(placed[thing.hand], apply3(axes, add(thing.to, apply3(inside, v)))), turn: r => mul3(axes, mul3(inside, r)) };
}

/** The thing laid into the hand. more: what keeps it out of the body in this picture (keepOut) */
function carry(pose, thing, more = null) {
  const swing = lift(pose, thing, more), { put, turn } = lie(thing, pose, swing);
  thing.tops.forEach((joint, i) => { pose.turned[joint] = turn(mul3(thing.turn, thing.own[i])); pose.placed[joint] = put(thing.at[i]); pose.follow(joint); });
}
/** A hand whose thing would go into the floor is lifted, the elbow gives way and the hand turns along by half. Gives the turn of what swings about its
 *  handle, or null */
function lift(pose, thing, more) {
  const { turned, placed, body } = pose, { arm, fore, hand } = body.sides[0],
    own = [hand, ...body.names.flatMap((name, j) => (/^LFinger/.test(name || '') ? [j] : []))];
  const turnHand = turn => { for (const j of own) turned[j] = mul3(turn, turned[j]); }, swing = more && thing.kind === 'hang' ? turnOf(more.turn) : null;
  if (more && !swing) { turnHand(turnOf(more.turn)); pose.follow(hand); }
  let lifted = false;                                                   // (a stand that had to be lifted ends on the floor, not above it)
  for (let round = 0; round < (thing.stand ? 12 : 6); round++) {
    const low = 0.06 - Math.min(...thing.hull.map(lie(thing, pose, swing).put).map(p => p[1])), way = more && !round ? more.way : NONE, was = turned[fore];
    if ((lifted ? Math.abs(low) : low) < 0.02 && !way.some(v => v)) { if (round) break; continue; }
    if (thing.stand && low >= 0.02) lifted = true;
    if (!bend(pose, arm, fore, hand, placed[hand].map((v, k) => v + way[k] + (k === 1 ? (lifted ? low : Math.max(0, low)) : 0)))) break;
    turnHand(part(mul3(turned[fore], transpose3(was)), 0.5));
    pose.follow(arm);
  }
  return swing;
}

/** Kept out of the legs, the coat, the trunk and the head: for every picture a turn (about the grip for what hangs from it, else of the hand at the wrist)
 *  and a way for the hand, both eased over the pictures; or null where nothing is in the way. poses: the body alone in each, loop: do they go round?,
 *  inside: insideOf (flesh.cjs). First out on the side the hand is on; where that leaves it inside (a rod across a lifted knee), over or under the bone,
 *  whichever is better for the whole motion. */
function keepOut(thing, poses, loop, inside) {
  const swings = thing.kind === 'hang', look = (f, more, side) => {
    const pose = poses[f].copy(), { put } = lie(thing, pose, lift(pose, thing, more)), grip = put(NONE);
    return [inside(pose, thing.spots.map(put), grip, put(thing.along), side), swings ? grip : pose.placed[thing.hand]];
  };
  const rest = all => {                                                 // how much is left, all together and at most; what was moved for it counts a little
    let sum = 0, most = 0;
    all.forEach((more, f) => {
      const [hit] = look(f, more, 0), far = hit ? size(hit.out) : 0;
      sum += far + (0.1 * size(more.way) + 0.1 * size(more.turn));
      most = Math.max(most, far);
    });
    return [sum, most];
  };
  let best = eased(poses.length, loop, look, 0, swings);
  if (!best) return null;
  let [least, most] = rest(best);
  if (most > 0.25) for (const side of [1, 2]) {
    const other = eased(poses.length, loop, look, side, swings), [sum] = other ? rest(other) : [Infinity];
    if (sum < least) { best = other; least = sum; }
  }
  return best;
}
/** turn and way for each picture: pushed out step by step and averaged over the pictures around, wide at first, then less and less; null where nothing had
 *  to move */
function eased(count, loop, look, side, swings) {
  const all = Array.from({ length: count }, () => ({ turn: NONE, way: NONE })),
    most = (v, limit) => { const l = size(v); return l > limit ? times(v, limit / l) : v; };
  for (const [reach, steps] of [[5, 8], [3, 5], [2, 3], [1, 0]]) {
    let moved = false;
    for (let f = 0; f < count; f++) for (let i = 0; i < steps; i++) {
      const [hit, pivot] = look(f, all[f], side);
      if (!hit) break;
      const own = all[f], arm = sub(hit.at, pivot),
        turn = most(add(own.turn, times(cross(arm, hit.out), 0.8 / (dot(arm, arm) + 0.2))), swings ? 0.6 : 0.5),
        push = sub(hit.out, cross(sub(turn, own.turn), arm));
      if (swings && !side) push[1] = Math.min(0, push[1]);              // (the hand makes room beside the body, it is not lifted for that)
      all[f] = { turn, way: most(add(own.way, times(push, 0.8)), 1.2) };
      moved = true;
    }
    if (!moved && reach > 3) return null;
    const was = all.slice(), at = i => was[loop ? (i + count * 4) % count : clamp(i, 0, count - 1)];
    for (let f = 0; f < count; f++) for (const k of ['turn', 'way']) {
      let sum = NONE, whole = 0;
      for (let i = -reach; i <= reach; i++) { const w = 1 + Math.cos(Math.PI * i / (reach + 1)); sum = add(sum, times(at(f + i)[k], w)); whole += w; }
      all[f] = { ...all[f], [k]: times(sum, 1 / whole) };
    }
  }
  return all;
}

module.exports = { carry, keepOut };
