'use strict';
// The arms' way out of the body (arms.cjs), found for all pictures of a motion together. Each picture by itself would take the way that is best there, and a
// hair's breadth can decide between none and a long one: the arm would jump. So an arm that hardly moves keeps one way for the whole motion, what is needed
// besides comes and goes softly, and a motion that passes through the pose of the standing one takes over that one's way there.
const { mul3, transpose3, apply3, RAD, add, sub, times, dot, size, unit, clamp, smooth, axisAngle, turnOf } = require('./geometry.cjs');
const { deepest, clearHands, swingOut } = require('./arms.cjs');

const STILL = 15 * RAD;                                                 // an arm that never turns further than this hardly moves
const NEAR = 10 * RAD, FAR = 35 * RAD;                                  // as close to a pose an arm is in it; from so far on it has nothing to do with it
const LENGTH = 0.3, DEPTH = 4;                                          // what a way costs for each radian, and for each unit something is left inside
const SOFT = [6, 4, 2, 1], SLOW = [10, 8, 6, 5];                        // over so many pictures around it is averaged, time after time; SLOW: a still arm
const SPREAD = 45 * RAD, LITTLE = 0.3;                                  // nobody holds an arm that far away for so little (a book under it)
const NONE = [[0, 0, 0], [0, 0, 0], [0, 0, 0]];

/** The way of an arm from one pose to another: how upper arm, forearm and hand are turned on, each its axis times its angle, seen from the chest */
function wayOf(from, to, { arm, fore, hand }, chest) {
  const back = transpose3(from.turned[chest]);
  return [arm, fore, hand].map(j => apply3(back, times(...axisAngle(mul3(to.turned[j], transpose3(from.turned[j]))))));
}
/** the arm of a pose moved that way; the fingers go along with the hand */
function go(pose, { arm, fore, hand }, way, chest) {
  const { turned, body } = pose, [upper, lower, end] = way.map(v => turnOf(apply3(turned[chest], v)));
  turned[arm] = mul3(upper, turned[arm]);
  turned[fore] = mul3(lower, turned[fore]);
  for (const [j, along] of [[hand, false], ...body.followers(hand)]) if (!along) turned[j] = mul3(end, turned[j]);
  pose.follow(arm);
}
/** how an arm hangs: the lines of upper arm and forearm, seen from the chest */
function linesOf({ turned, placed }, { arm, fore, hand }, chest) {
  const back = transpose3(turned[chest]);
  return [[arm, fore], [fore, hand]].map(([a, b]) => apply3(back, unit(sub(placed[b], placed[a]))));
}
/** the angle between two of those */
const apart = (a, b) => Math.max(...a.map((line, i) => Math.acos(clamp(dot(line, b[i]), -1, 1))));
/** ways averaged over the pictures around; loop: after how many pictures the motion begins again, or 0 */
function averaged(ways, reach, loop) {
  const at = i => ways[loop ? (i + loop * 4) % loop : clamp(i, 0, ways.length - 1)];
  return ways.map((_, f) => NONE.map((none, k) => {
    let sum = none, whole = 0;
    for (let i = -reach; i <= reach; i++) { const w = 1 + Math.cos(Math.PI * i / (reach + 1)); sum = add(sum, times(at(f + i)[k], w)); whole += w; }
    return times(sum, 1 / whole);
  }));
}

/** Brings the arms of all poses out of the body. poses: the body alone in each picture of a motion, pictures: the hero's (hero.cjs), standing: what this gave
 *  for the standing motion, or null. Gives for each arm { way: the first picture's, lines: how the arm hung there before, stays: whether it was left so } */
function steady(model, poses, pictures, standing) {
  const { body } = model, { sides } = body, chest = body.find('Spine1'), headings = pictures.map(picture => picture.heading('Hips')), last = poses.length - 1;
  const clear = (pose, f) => { clearHands(pose, model, pictures[f], headings[f]); swingOut(pose, model, headings[f]); return pose; };
  const moved = (f, ways) => { const pose = poses[f].copy(); ways.forEach((way, side) => way && go(pose, sides[side], way, chest)); return pose; };
  const inside = (side, way, f) => deepest(moved(f, sides.map((_, i) => (i === side ? way : null))), model, pictures[f], headings[f], side).worst;
  const hung = sides.map(limb => poses.map(pose => linesOf(pose, limb, chest))), still = hung.map(lines => lines.every(line => apart(line, lines[0]) < STILL)),
    loop = hung.every(lines => apart(lines[0], lines[last]) < RAD) ? last : 0;
  const alone = poses.map((pose, f) => { const free = clear(pose.copy(), f); return sides.map(limb => wayOf(pose, free, limb, chest)); });

  const near = hung.map((all, side) => all.map(lines => (standing ? 1 - smooth((apart(lines, standing[side].lines) - NEAR) / (FAR - NEAR)) : 0))),
    stays = near.map((all, side) => (standing && standing[side].stays ? all : all.map(() => 0)));

  let ways = sides.map((_, side) => {
    const first = near[side].map(share => (share ? standing[side].way.map(v => times(v, share)) : NONE));
    if (!still[side]) return first;
    // one for all pictures: that of any of them which leaves least inside, and of such the one closest to where the arm comes from
    let best = first[0], least = Infinity;
    for (const way of [first[0], NONE, ...alone.map(both => both[side])]) {
      let cost = LENGTH * (size(sub(way[0], first[0][0])) + size(sub(way[1], first[0][1])));
      for (let f = 0; f <= last && cost < least; f++) cost += DEPTH * inside(side, way, f) / (last + 1);
      if (cost < least - 1e-9) { best = way; least = cost; }
    }
    if (size(best[0]) <= SPREAD || poses.reduce((sum, _, f) => sum + inside(side, NONE, f), 0) > LITTLE * poses.length) return poses.map(() => best);
    stays[side].fill(1);
    return poses.map(() => NONE);
  });
  SOFT.forEach((reach, round) => {                                      // what is needed besides
    const free = poses.map((_, f) => clear(moved(f, ways.map(way => way[f])), f));
    ways = sides.map((limb, side) => averaged(poses.map((pose, f) => wayOf(pose, free[f], limb, chest)), still[side] ? SLOW[round] : reach, loop)
      .map((way, f) => way.map(v => times(v, 1 - stays[side][f]))));
  });
  poses.forEach((pose, f) => sides.forEach((limb, side) => go(pose, limb, ways[side][f], chest)));
  return sides.map((_, side) => ({ way: ways[side][0], lines: hung[side][0], stays: stays[side][0] === 1 }));
}

module.exports = { steady };
