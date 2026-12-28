'use strict';
// Hair, coats, skirts, sleeves, ribbons, straps: chains of the model's own joints, on no limb, that are long enough to hang. The deeper a joint in its
// chain, the more it keeps to the way it hangs at rest under a standing body. Here is which joints those are, how much each hangs, and how close it may
// come to arms, trunk and legs: never closer than at rest.
const { sub, times, dot, size, unit, clamp } = require('./geometry.cjs');

// bones that nothing goes through: from, to, how thick it usually is; Knees: the middle between both
const LIMBS = [['Spine0', 'Neck'], ['LArm', 'LForeArm'], ['LForeArm', 'LHand'], ['RArm', 'RForeArm'], ['RForeArm', 'RHand'], ['Hips', 'Knees'],
  ['LThigh', 'LLeg'], ['LLeg', 'LFoot'], ['RThigh', 'RLeg'], ['RLeg', 'RFoot']];
const RADIUS = { Hips: 3.2, Spine0: 1.15, Arm: 0.55, ForeArm: 0.6, Thigh: 0.8, Leg: 0.6 };
const FROM_ABOVE = /Head|Neck|Spine1|Arm|Hand/;                         // what hangs from here keeps off the knees as well (coats hang there themselves)

// What hangs, by its name (the files use the same words in all of them); everything else keeps to the joint it sits on.
const SOFT = new RegExp(['hair|sleeve|cuff|skir[tf]|ribb?on|libbon|scarf|muffler|jac?ket|jaket|jersey|coat|cloth|dress|cloak|mant|poncho|shawl|stole|stall',
  'apron|shirt|suit|hem|obi|tie|fur|frill|belt|band|string|cord|chain|strap|rope|towel|tassel|fringe|tail|braid|bow|knot|veil|shide|hachimaki|necklace',
  'waist(?!bag|ball|parts)|beard|yoke|flap'].join('|'), 'i');
const STIFF = /twist|bag_?belt|collar|hood(?!_?str)|elbow|headband|hairband|armband|mask/i;
const DANGLES = /pendant|ornament|megastone|cellphone|dogtag|pochette|acce|^cam\d/i, STRAPS = /belt|string|cord|chain|strap|rope|^cam\d/i;
const HELD = /^[LR]?_?(bag|case|camera|basket|bucket)/i, FIXED = /Finger|Jaw|Lip|Teeth|Mayu|Eye|EffBall|HandTwist|^node|^Origin/;
const LONG = 2.2;                                                       // a chain of at least this length hangs
const HANG = [0.35, 0.65, 0.85, 0.95], STRAP_HANG = [0.7, 0.9, 0.95], SLEEVE_HANG = [0.85, 0.92, 0.95];      // how much, by the depth in the chain
const LIMB_TO = {                                                       // the line of an arm or leg at each of its joints
  Arm: ['Arm', 'ForeArm'], ForeArm: ['ForeArm', 'Hand'], Hand: ['ForeArm', 'Hand'], Thigh: ['Thigh', 'Leg'], Leg: ['Leg', 'Foot'], Foot: ['Leg', 'Foot'] };

/** where a joint of LIMBS is; at: name -> place */
const limbAt = (name, at) => (name === 'Knees' ? at('LLeg').map((v, k) => (v + at('RLeg')[k]) / 2) : at(name));
/** the nearest points of the lines a-b and c-d: [distance, how far along the first, the way from the second to the first] */
function nearest(a, b, c, d) {
  let best = [Infinity, 0, [0, 0, 1]];
  for (let i = 1; i <= 6; i++) {
    const s = i / 6, q = a.map((v, k) => v + (b[k] - v) * s), line = sub(d, c), t = clamp(dot(sub(q, c), line) / (dot(line, line) || 1), 0, 1);
    const off = sub(q, c.map((v, k) => v + line[k] * t)), far = size(off);
    if (far < best[0]) best = [far, s, off];
  }
  return best;
}

/** For every joint null, or how it hangs: { next: the joint its strip ends at, top: the joint of the body its chain hangs from, share: how much, swing: the
 *  way it lies at rest when it swings straight down (else it keeps the turn it has at rest), room: for each of LIMBS how far it stays off, most: how far it
 *  is pushed at most } */
function hangingOf(body) {
  const { names, role, children } = body, out = names.map(() => null), place = name => body.at(body.find(name)),
    gap = (a, b) => size(sub(body.at(a), body.at(b)));
  const free = j => names[j] && !role[j] && !FIXED.test(names[j]), reach = j => Math.max(0, ...children[j].filter(free).map(k => gap(k, j) + reach(k)));
  const holder = j => { for (let k = j; k >= 0; k = body.parents[k]) if (role[k]) return role[k]; return ''; };
  // how wide the skirt or coat stands around the hips and thighs, for what hangs from the arms
  const hips = place('Hips'), knees = limbAt('Knees', place), wide = names.flatMap((name, j) => {
    const skirt = name && !role[j] && /Hips|Spine0/.test(holder(j)) && /skirt|coat|dress|cloth|apron|hem/i.test(name), at = skirt && body.at(j);
    return at && at[1] < hips[1] && at[1] > knees[1] - 1 ? [Math.hypot(at[0] - hips[0], at[2] - hips[2]) + 0.25] : [];
  });
  const skirts = Math.max(1.7, ...wide);

  const visit = (j, top, limb, chain, tubeAbove) => {
    const name = names[j], next = children[j].filter(free).sort((a, b) => reach(b) - reach(a))[0];
    let own = chain && { ...chain, depth: chain.depth + 1 }, tube = false;
    if (next === undefined) own = null;
    else if (gap(j, next) < 0.05) own = chain;                          // two joints in one place: the second one hangs
    else {
      const line = unit(sub(body.at(next), body.at(j))), strap = STRAPS.test(name), held = HELD.test(name) && /Shoulder|Arm|Hand/.test(top);
      let run = line, covered = false, below = false;
      if (limb) {
        const v = sub(body.at(j), limb.from), along = dot(v, limb.axis), off = size(sub(v, times(limb.axis, along))),
          straight = Math.abs(dot(line, limb.axis)) > 0.85;
        tube = off < 0.4 && !strap && !held && (straight || tubeAbove);      // cloth around the limb; its last joint may only have a strap to point at
        if (tube && !straight) run = limb.axis;
        covered = tube && along < limb.tip * 0.6;                       // the limb is still inside
        below = /Arm|Hand/.test(top) && !tube && Math.abs(dot(line, limb.axis)) < 0.7;      // a wide sleeve, sewn along the arm's underside
      }
      const soft = !STIFF.test(name) && (SOFT.test(name) || held || (DANGLES.test(name) && line[1] < -0.6));
      if (own && strap && !own.strap && limb) own = null;               // a strap on a sleeve hangs for itself
      if (covered) own = null;
      else if (!own && soft && reach(j) > (held ? 0.3 : limb || /skirt/i.test(name) ? 1 : LONG)) {
        own = { depth: 0, strap, list: strap || held ? STRAP_HANG : below ? SLEEVE_HANG : HANG };
      }
      if (own) {
        // straps that stand off level from the body in the file are drawn stiff there: they, and all that hangs on an arm or leg, swing straight down
        const flat = v => Math.hypot(v[0] - hips[0], v[2] - hips[2]),
          level = strap && Math.abs(line[1]) < 0.5 && flat(body.at(next)) - flat(body.at(j)) > 0.6 * gap(j, next);
        // (what lies back or stands up at rest is stiff: a topknot, combed hair, a tutu)
        const swing = limb || held || level ? run : null, falls = swing ? 1 : clamp((-line[1] - 0.2) / 0.5, 0, 1);
        out[j] = { next, top, room: roomOf(j, next, limb && /Arm|Hand/.test(top)), share: own.list[Math.min(own.depth, own.list.length - 1)] * falls, swing,
          most: /Hips|Spine0|Thigh|Leg/.test(top) ? 1.5 : /Arm|Hand/.test(top) ? 1.2 : 0.7 };
      }
    }
    for (const k of children[j].filter(free)) visit(k, top, limb, own, tube);
  };
  const roomOf = (j, next, sleeve) => {
    const room = {}, off = (from, to) => nearest(body.at(j), body.at(next), limbAt(from, place), limbAt(to, place))[0] * 0.95;
    for (const [from, to] of LIMBS) room[from] = Math.min(RADIUS[from.replace(/^[LR](?=[A-Z])/, '')], off(from, to));
    if (sleeve) {
      room.Hips = Math.min(room.Hips, skirts);
      for (const [from, to] of LIMBS) if (/Thigh|Leg$/.test(from)) room[from] = Math.max(room[from], Math.min(off(from, to), skirts > 1.7 ? skirts * 0.85 : 0));
    }
    return room;
  };
  names.forEach((name, j) => { const up = role[body.parents[j]]; if (free(j) && up) visit(j, up, limbLine(body, up), null, false); });
  return out;
}
/** an arm's or leg's own line from a joint on, and how far it goes on from there (an arm: to the tips of the fingers); null for the trunk */
function limbLine(body, top) {
  const [side, name] = [top[0], top.slice(1)], pair = /^[LR]/.test(top) && LIMB_TO[name];
  if (!pair) return null;
  const at = role => body.at(body.find(side + role)), gap = (a, b) => size(sub(at(a), at(b))),
    fingers = body.names.flatMap((q, j) => ((q || '').startsWith(`${side}Finger`) ? [body.at(j)] : []));
  const hand = Math.max(0.5, ...fingers.map(p => size(sub(p, at('Hand'))) + 0.35)), fore = gap('ForeArm', 'Hand'), shin = gap('Leg', 'Foot');
  const tip = { Hand: hand, ForeArm: fore + hand, Arm: gap('Arm', 'ForeArm') + fore + hand, Leg: shin, Thigh: gap('Thigh', 'Leg') + shin, Foot: 1 }[name];
  return { from: at(name), axis: unit(sub(at(pair[1]), at(pair[0]))), tip };
}

module.exports = { LIMBS, FROM_ABOVE, limbAt, nearest, hangingOf };
