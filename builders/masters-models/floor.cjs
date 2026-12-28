'use strict';
// Feet, knees, hands and fingers on the floor. The hero's turns bring the model's own limbs nearly there; the rest is done by bending arms and legs, whose
// bones keep their length.
const { mul3, apply3, turnBetween, Y, sub, dot, cross, size, unit, clamp, about } = require('./geometry.cjs');
const { FOUR, THREE } = require('./hand.cjs');

/** Two bones bent so that the end of the lower one is at `goal`; how the end itself is turned stays. Gives false where they cannot */
function bend({ turned, placed }, a, b, c, goal) {
  const up = sub(placed[b], placed[a]), low = sub(placed[c], placed[b]), la = size(up), lb = size(low), to = sub(goal, placed[a]), hinge = cross(up, low);
  if (la < 0.1 || lb < 0.1 || size(hinge) < 1e-3 * la * lb) return false;
  const far = Math.max(Math.abs(la - lb) * 1.05 + 0.05, Math.min((la + lb) * 0.995, size(to))), axis = unit(hinge);
  const open = about(axis, Math.acos(clamp((far * far - la * la - lb * lb) / (2 * la * lb), -1, 1)) - Math.acos(clamp(dot(up, low) / (la * lb), -1, 1)));
  const line = apply3(open, low).map((v, k) => v + up[k]), aim = turnBetween(unit(line), unit(to));
  turned[a] = mul3(aim, turned[a]);
  turned[b] = mul3(aim, mul3(open, turned[b]));
  return true;
}

/** for each foot the way from the joint of its toes to the sole at the very front of the shoe */
function toeTips(body) {
  return body.sides.map(({ toe }) => {
    const own = body.points.filter(p => p.joint === toe).map(p => p.at);
    if (own.length < 3) return [0, 0, 0];
    const front = own.reduce((best, p) => (p[2] > best[2] ? p : best)), low = Math.min(...own.filter(p => p[2] > front[2] - 0.35).map(p => p[1]));
    return sub([front[0], low, front[2]], body.at(toe));
  });
}
/** the body lifted until knees and hands are above the floor, the feet left where they are, the front of each shoe bent on the floor; hands: hands.cjs */
function plant(pose, tips, hands) {
  const { turned, placed, body } = pose, { hips, sides } = body, feet = sides.map(({ foot }) => [...placed[foot]]);
  sides.forEach(({ toe }, i) => { feet[i][1] += Math.max(0, body.at(toe)[1] * 0.8 - placed[toe][1]); });
  for (let round = 0; round < 4; round++) {
    const deep = Math.max(0, ...sides.map(({ leg }) => 0.75 - placed[leg][1])),
      loose = Math.max(...sides.map(({ foot }, i) => Math.abs(feet[i][1] - placed[foot][1])));
    if (deep < 0.02 && loose < 0.02) break;
    placed[hips] = [placed[hips][0], placed[hips][1] + deep, placed[hips][2]];
    pose.follow(hips);
    sides.forEach(({ thigh, leg, foot }, i) => { if (bend(pose, thigh, leg, foot, feet[i])) pose.follow(thigh); });
  }
  sides.forEach(({ toe }, i) => {
    const v = apply3(turned[toe], tips[i]), long = size(v), low = 0.02 - (placed[toe][1] + v[1]);
    if (low < 0.02 || long < 0.2) return;
    const lift = Math.asin(clamp((v[1] + low) / long, -1, 1)) - Math.asin(v[1] / long), axis = cross(v, Y), side = size(axis);
    if (side > 0.05 * long) { turned[toe] = mul3(about(axis.map(x => x / side), Math.min(1.2, lift)), turned[toe]); pose.follow(toe); }
  });
  sides.forEach((limb, i) => raise(pose, limb, hands[i], 3));
}

const GIVE = 5 * Math.PI / 180;
/** A finger on the floor gives way at its root, about its own hinge, as in a hand that leans on the ground: [the hinge, how far, how deep it is in even
 *  then] */
function give({ turned, placed }, h, finger) {
  const thin = h.thick[0], o = placed[h.joints[finger * 3]], axis = apply3(turned[h.hand], h.axes.slice(6, 9)),
    v = [1, 2].map(k => sub(placed[h.joints[finger * 3 + k]], o));
  v.push(v[1].map((x, k) => x + (x - v[0][k]) * 0.8));                  // (its tip)
  let way = h.side === 'L' ? 1 : -1, steps = 9;
  if (finger) {                                                         // (60 degrees past the straight hand)
    const back = dot(v[0], apply3(turned[h.hand], h.axes.slice(3, 6))) * way, ahead = dot(v[0], apply3(turned[h.hand], h.axes.slice(0, 3)));
    steps = clamp(Math.trunc(12 - Math.atan2(back, ahead) / GIVE), 0, 16);
  } else {                                                              // (the thumb straight up)
    const l = Math.hypot(v[2][0], v[2][2]);
    if (l > 0.1) { axis[0] = -v[2][2] / l; axis[1] = 0; axis[2] = v[2][0] / l; way = 1; }
  }
  const deepest = (places, a) => Math.max(...places.map(q => {
    const along = dot(q, axis) * axis[1];
    return thin - o[1] - along - Math.cos(a) * (q[1] - along) - Math.sin(a) * (axis[2] * q[0] - axis[0] * q[2]);
  }));
  if (deepest([v[2]], 4 * GIVE * way) > thin - o[1] - v[2][1]) way = -way;      // (to the back of the hand, or towards the palm where only that leads up)
  let best = 9, most = 0, last = 0;
  for (let i = 0; i <= steps; i++) {
    const a = i * GIVE * way, deep = deepest(v, a);
    if (deep <= 0) return [axis, i ? a - GIVE * way * deep / (deep - last) : 0, deep];
    if (deep < best) { best = deep; most = a; }
    last = deep;
  }
  return [axis, most, best];
}
/** the fingers of a hand that have a row of joints of their own: a mitten has one for four */
const rows = h => [0, ...FOUR].filter(c => h.joints.indexOf(h.joints[c * 3]) === c * 3);
/** the fingers of both hands laid on the floor where they would go into it */
function layFingers(pose, hands) {
  for (const h of hands) if (h) for (const c of rows(h)) {
    const [axis, angle] = give(pose, h, c);
    if (Math.abs(angle) < 0.005) continue;
    const turn = about(axis, angle);
    for (const k of THREE) { const j = h.joints[c * 3 + k]; pose.turned[j] = mul3(turn, pose.turned[j]); }
    pose.follow(h.joints[c * 3]);
  }
}
/** a hand lifted out of the floor, with its wrist, its fingers and their tips; the elbow gives way */
function raise(pose, { arm, fore, hand }, h, rounds) {
  const { placed } = pose;
  for (let round = 0; round < rounds; round++) {
    let deep = 0.3 - placed[hand][1];
    if (h) for (const c of rows(h)) deep = Math.max(deep, h.thick[1] - placed[h.joints[c * 3]][1], give(pose, h, c)[2]);
    if (deep < 0.02 || !bend(pose, arm, fore, hand, [placed[hand][0], placed[hand][1] + deep, placed[hand][2]])) break;
    pose.follow(arm);
  }
}

const EASE = 0.12, HAND = [0.3, 0.95], KICK = Math.PI / 3;
/** A body in a long gown does not go down as deep as one in trousers: the hips keep at least `least` of the height they have at rest, softly from EASE
 *  above that on. The feet stay where they are (one that is out of reach then is drawn in); a leg that is off the floor goes along with the body, and its
 *  knee is lowered. But a hand that rests on the floor has to stay there: the lower the hero's lower one is, beside the hips (`low`), the less the body is
 *  held up, and not at all on the floor. */
function rise(pose, least, low) {
  const { turned, placed, body } = pose, { hips } = body, high = body.at(hips)[1], deep = Math.max(0, (least + EASE - placed[hips][1] / high) / EASE);
  const legs = body.sides.map(({ thigh, leg, foot }) => [thigh, leg, foot]), stand = legs.map(([, , foot]) => body.at(foot)[1]),
    now = legs.map(leg => leg.map(j => placed[j]));
  const air = now.map(([, , c], i) => clamp((c[1] - stand[i] - 0.4) / 0.8, 0, 1)), long = now.map(([a, b, c]) => (size(sub(b, a)) + size(sub(c, b))) * 0.985);
  const free = clamp((HAND[1] - low) / (HAND[1] - HAND[0]), 0, 1), room = now.map(([a, , c], i) => (long[i] - (a[1] - c[1])) / Math.max(0.05, 1 - air[i]));
  const up = Math.max(0, Math.min(high * EASE * (deep - Math.tanh(deep)) * (1 - free), ...room));
  if (up > 0.005) {
    placed[hips] = [placed[hips][0], placed[hips][1] + up, placed[hips][2]];
    pose.follow(hips);
    now.forEach(([a, , c], i) => {
      const from = placed[legs[i][0]], y = c[1] + up * air[i], x = c[0] - a[0], z = c[2] - a[2], far = Math.hypot(x, z);
      const reach = Math.sqrt(Math.max(0, long[i] ** 2 - (from[1] - y) ** 2)), k = far > reach ? reach / far : 1;
      if (bend(pose, ...legs[i], [a[0] + x * k, y, a[2] + z * k])) pose.follow(legs[i][0]);
    });
  }
  legs.forEach(([thigh, leg, foot], i) => {
    const line = sub(placed[leg], placed[thigh]), lean = Math.acos(clamp(-line[1] / size(line), -1, 1));
    const over = (lean - KICK * 0.75 - KICK * 0.25 * Math.tanh((lean - KICK * 0.75) / (KICK * 0.25))) * air[i], axis = cross(line, [0, -1, 0]);
    if (lean < KICK * 0.75 || over < 0.005 || size(axis) < 0.05) return;
    turned[thigh] = mul3(about(unit(axis), over), turned[thigh]);
    pose.follow(thigh);
    if (stand[i] - placed[foot][1] < 0.02) return;
    if (bend(pose, thigh, leg, foot, [placed[foot][0], stand[i], placed[foot][2]])) pose.follow(thigh);
  });
}

module.exports = { bend, toeTips, plant, layFingers, raise, rise };
