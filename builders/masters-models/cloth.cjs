'use strict';
// Skirts and coats over the legs, all strips of one at once. cover.cjs turns each strip by itself; a knee raised high then lifts a long gown like a plate,
// or comes out between two strips. For the models that masters-source marks (`gown`) the cloth is laid over the legs instead (lay.cjs). Here is what takes
// part in that: the joints of the strips, points of their cloth, each moved by up to four joints and with the side of each thigh and shin it is on at rest,
// and pairs of points across two strips that must not come too far apart.
const { sub, times, dot, size, unit, clamp } = require('./geometry.cjs');
const { FLOOR } = require('./cover.cjs');

// what the game's reader takes at most: strips, points, pairs, other joints, joints for a point, steps along a leg
const NODES = 64, POINTS = 240, LINKS = 96, OTHERS = 48, PARTS = 4, STAGES = 10;
const WHOLE = -9;                                                       // the seat as a whole; its halves are -1 less the number of their thigh
const RAMP = 0.12;                                                      // cloth comes down to nothing slowly beside a leg: by so much from step to step
const EVEN = 0.4, FEWER = 0.5, STRETCH = 1.5;
const MANTLE = /mant|cloak|cape|robe/i;

const gap = (a, b) => Math.hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
const mainOf = parts => parts.reduce((a, b) => (b[1] > a[1] ? b : a))[0];
/** a place against a line: how far along it, and the way from the line to it */
const beside = (p, { from, dir }) => { const v = sub(p, from), s = dot(v, dir); return [s, sub(v, times(dir, s))]; };

/** the joints of a mantle that hangs from the breast and is closed round the legs down to below the knees: it lies over them like a gown (one that is open
 *  in front does not) */
function mantleOf(body, loose) {
  const own = loose.map((h, j) => Boolean(h && h.points && !h.swing && /Spine[12]|Neck|Shoulder|Chest/.test(h.top) && MANTLE.test(body.names[j]))),
    hips = body.at(body.hips), knee = body.at(body.sides[0].leg)[1];
  const ends = own.flatMap((v, j) => {
    const end = v && !own[loose[j].next] && body.at(loose[j].next);
    return end && end[1] < knee ? [Math.atan2(end[0] - hips[0], end[2] - hips[2]) * 180 / Math.PI] : [];
  });
  const around = [a => Math.abs(a) < 35, a => Math.abs(a) > 145, a => a > 60 && a < 120, a => a < -60 && a > -120];
  return around.every(side => ends.some(side)) ? own : own.map(() => false);
}
/** Such a mantle keeps from the trunk what it has at rest, or the belly comes out in front when the body leans back; and its front is not pushed behind an
 *  arm that crosses the breast, as hair is. */
function keepOffTrunk(body, loose) {
  const at = name => body.at(body.find(name)), from = at('Spine0'), line = sub(at('Neck'), from);
  const apart = (a, b) => Math.min(...[1, 2, 3, 4, 5, 6].map(i => {
    const p = a.map((v, k) => v + (b[k] - v) * i / 6), t = clamp(dot(sub(p, from), line) / dot(line, line), 0, 1);
    return size(sub(p, from.map((v, k) => v + line[k] * t)));
  }));
  loose.forEach((h, j) => {
    if (!h || h.swing || !MANTLE.test(body.names[j]) || !/Spine|Neck|Shoulder|Chest/.test(h.top)) return;
    h.room.Spine0 = Math.max(h.room.Spine0, Math.min(3, apart(body.at(j), body.at(h.next)) * 0.95));
    if (body.at(h.next)[2] > at('Hips')[2] + 0.5) for (const limb of Object.keys(h.room)) if (/Arm$/.test(limb)) h.room[limb] = 0;
  });
}

/** which joints take part */
function stripsOf(body, loose) {
  const over = mantleOf(body, loose), own = loose.map((h, j) => {
    const name = body.names[j], from = h && /Hips|Spine0|Thigh|Leg/.test(h.top) && !/hair|tail|ribb?on|belt|string|cord|scarf/i.test(name);
    return over[j] || Boolean(from && (h.swing ? /Thigh|Leg/.test(h.top) && /skir[tf]|coat|dress|hem|apron|robe/i.test(name) : h.points));
  });
  return { own, over };
}

/** The places of the model's points, each once: { at, parts: [joint, weight], main: the joint that moves it most, cloth: how much of it the strips move };
 *  and its triangles: skin, faces of cloth and their edges */
function placesOf(body, own) {
  const all = [], known = new Map(), ids = body.points.map(({ at, parts }) => {
    const key = `${at.map(v => Math.round(v * 20)).join()}:${parts.map(part => part.joint).join('-')}`;
    if (!known.has(key)) {
      const list = parts.map(part => [part.joint, part.weight]);
      known.set(key, all.push({ at, parts: list, main: mainOf(list), cloth: parts.reduce((sum, part) => sum + (own[part.joint] ? part.weight : 0), 0) }) - 1);
    }
    return known.get(key);
  });
  const edges = new Map(), faces = [], skin = [];
  for (const triangle of body.triangles) {
    const t = triangle.map(i => ids[i]);
    if (t.every(k => all[k].cloth < 0.1)) skin.push(t);
    if (!t.some(k => all[k].cloth > 0.3)) continue;
    faces.push(t);
    for (const [a, b] of [[t[0], t[1]], [t[1], t[2]], [t[2], t[0]]]) {
      const [low, high] = a < b ? [a, b] : [b, a];
      if (a !== b) edges.set(low * 65536 + high, [low, high]);
    }
  }
  return { all, skin, faces, edges: [...edges.values()] };
}
/** the middle of some places, moved by all their joints */
function between(list) {
  const parts = new Map(), at = [0, 0, 0];
  for (const p of list) {
    p.at.forEach((v, i) => { at[i] += v / list.length; });
    for (const [j, weight] of p.parts) parts.set(j, (parts.get(j) || 0) + weight / list.length);
  }
  return { at, parts: [...parts], main: mainOf([...parts]), cloth: list.reduce((sum, p) => sum + p.cloth / list.length, 0) };
}

/** What the cloth lies on: thighs, shins and the seat, from the waist to a little under the hip joints. { a, b, from, dir, long, more, radius, side, knee,
 *  thick: how thick in STAGES along it }. The seat does not turn against the hips: as a round whole it keeps the cloth as far from the middle as at rest,
 *  and as its two halves, for it is not round and comes through a coat that is turned. */
function legsUnder(body, limbs, { all, skin }) {
  const hips = body.at(body.hips), sideOf = b => body.names[b.a][0], isShin = b => /Leg$/.test(body.names[b.a]), isThigh = b => /Thigh$/.test(body.names[b.a]);
  const heel = (side, p) => { const o = sub(p.at, body.at(body.find(`${side}Foot`))); return o[2] < 0.2 ? o : null; };
  const seat = [...new Set(skin.filter(t => t.every(k => all[k].main === body.hips)).flat())].map(k => all[k].at),
    thighs = body.sides.map(({ thigh }) => body.at(thigh)[1]);
  const bones = limbs.map(b => {
    // a shin goes on to the sole of its shoe, and has the heel at its end: a leg that is thrown back holds the cloth up with it
    const soles = isShin(b) ? all.filter(p => p.main === body.find(`${sideOf(b)}Foot`)).map(p => heel(sideOf(b), p)).filter(Boolean).map(o => -o[1]) : [],
      more = isShin(b) ? Math.max(b.more, Math.min(2, Math.max(0, ...soles))) : b.more;
    return { ...b, more, long: gap(body.at(b.a), body.at(b.b)) + more, side: 0, knee: isShin(b) };
  });
  for (const side of [0, 1, -1]) {
    const own = seat.filter(p => (p[0] - hips[0]) * side >= 0), low = Math.min(...thighs),
      top = Math.max(low + 0.5, own.length ? Math.min(hips[1] + 2.5, Math.max(...own.map(p => p[1]))) : hips[1] + 1);
    const of = limbs.findIndex(b => isThigh(b) && (body.at(b.a)[0] - hips[0]) * side > 0), z = own.map(p => p[2]);
    const from = side ? [body.at(limbs[of].a)[0], top, own.length ? (Math.min(...z) + Math.max(...z)) / 2 : hips[2]] : [hips[0], top, hips[2]];
    bones.push({ a: body.hips, b: side ? -1 - of : WHOLE, from, dir: [0, -1, 0], long: top - low + 0.8, more: 0, radius: 1.2, side, knee: false });
  }
  const full = body.fullLegs(all.map(({ at, main }) => ({ at, joint: main })));
  for (const b of bones) {
    // how thick each really is: a coat often has no thigh under it, and nothing has to be lifted off that
    const reach = new Array(STAGES).fill(0), side = sideOf(b), on = b.b < 0 ? [body.hips] : ['Thigh', 'Leg'].map(name => body.find(side + name)),
      foot = b.knee ? body.find(`${side}Foot`) : -1;
    for (const t of skin) {
      if (!t.every(k => on.includes(all[k].main) || (all[k].main === foot && heel(side, all[k])))) continue;
      if (b.b < 0 && t.some(k => (all[k].at[0] - hips[0]) * b.side < 0)) continue;
      const [p, q, r] = t.map(k => full[k].at), n = clamp(Math.ceil(Math.max(gap(p, q), gap(q, r), gap(r, p)) / 0.25), 1, 12);
      for (let u = 0; u <= n; u++) for (let v = 0; u + v <= n; v++) {
        const [s, off] = beside(p.map((x, k) => (x * u + q[k] * v + r[k] * (n - u - v)) / n), b), k = Math.floor(s / b.long * STAGES);
        if (k >= 0 && k < STAGES) reach[k] = Math.max(reach[k], Math.min(2.5, size(off)));
      }
    }
    b.thick = reach.map((_, k) => Math.max(0, ...reach.map((r, m) => (r ? r - RAMP * Math.max(0, Math.abs(k - m) - 1) : 0))));
  }
  bones.forEach((thigh, i) => {
    // many gowns have no thighs under them, only what is seen of the legs: the cloth lies over such a knee as if the leg went on
    if (!isThigh(thigh)) return;
    const shin = bones[i + 1].thick, cut = !thigh.thick.slice(0, STAGES / 2).some(Boolean), most = Math.max(...(cut ? shin : shin.slice(0, 2))),
      at = shin.indexOf(most);
    if (cut) bones[i + 1].thick = shin.map((v, k) => (k < at ? most : v));
    thigh.thick = thigh.thick.map((v, k) => Math.max(v, most - RAMP * (STAGES - 1 - k)));
  });
  return bones;
}
const thickAt = (b, s) => b.thick[clamp(Math.floor(s / b.long * STAGES), 0, STAGES - 1)];

/** some of a list spread as evenly as they go, no nearer to each other than `near`: added to `out` one by one, each the furthest from all before; weigh:
 *  how much each one's distance counts */
function spread(list, place, count, near, out = [], weigh = () => 1) {
  if (!list.length) return out;
  const much = list.map(weigh), at = list.map(place), far = at.map((p, i) => much[i] * Math.min(Infinity, ...out.map(q => gap(p, place(q)))));
  let next = out.length ? far.indexOf(Math.max(...far)) : at.reduce((low, p, i) => (p[1] < at[low][1] ? i : low), 0);
  while (out.length < count && far[next] >= near) {
    const from = at[next];
    out.push(list[next]);
    next = -1;
    at.forEach((p, i) => { far[i] = Math.min(far[i], much[i] * gap(p, from)); if (next < 0 || far[i] > far[next]) next = i; });
  }
  return out;
}

/** What takes part when a model's cloth is laid over its legs, or null where there is nothing of that kind.
 *  { least: how high the hips stay at least (floor.cjs), stand: the feet's heights, hips, high: their height, nodes: the strips, node: joint -> its place
 *  in there, others: joints they hang on, legs, points, links } */
function clothOf(body, loose, limbs) {
  if (!body.gown) return null;
  const { own, over } = stripsOf(body, loose), list = own.flatMap((v, j) => (v ? [j] : [])), hips = body.at(body.hips);
  if (list.length < 2 || list.length > NODES) return null;
  if (over.some(Boolean)) keepOffTrunk(body, loose);
  // A strip's outer side. A tight skirt's strips hang from the thighs, and go round both: away from the middle, and so where a strip lies so level that its
  // side is up or down.
  const outOf = j => {
    const { out, next } = loose[j], [x, , z] = sub(out ? body.at(j).map((v, k) => (v + body.at(next)[k]) / 2) : body.at(j), hips);
    if (out && Math.hypot(out[0], out[2]) >= 0.3) return out;
    return Math.hypot(x, z) > 0.1 ? unit([x, 0, z]) : [0, 0, 1];
  };
  const nodes = list.map(j => {
    const { next, share } = loose[j], up = body.parents[j];
    return { joint: j, next, up, share, arm: sub(body.at(next), body.at(j)), out: outOf(j), first: sub(body.at(j), body.at(up)) };
  });
  const node = new Map(nodes.map((q, k) => [q.joint, k])), places = placesOf(body, own), { all, edges } = places, legs = legsUnder(body, limbs, places);
  for (const q of nodes) if (!own[q.next]) q.arm = clothLine(body, q, all);

  /** a place as its joints move it: how far along its strip it is, and how far from it */
  const pointOf = ({ at, parts }) => {
    const top = parts.slice().sort((a, b) => b[1] - a[1] || a[0] - b[0]).slice(0, PARTS), sum = top.reduce((s, [, weight]) => s + weight, 0);
    return { at, parts: top.map(([joint, weight]) => {
      const from = sub(at, body.at(joint)), k = node.has(joint) ? node.get(joint) : -1, arm = k >= 0 ? nodes[k].arm : [0, 0, 0],
        along = k >= 0 ? clamp(dot(from, arm) / dot(arm, arm), 0, 1) : 0;
      return { joint, node: k, weight: weight / sum, along, from: sub(from, times(arm, along)) };
    }) };
  };
  /** the joint of the body that a strip hangs from */
  const holder = j => { let k = node.get(j); while (node.has(nodes[k].up)) k = node.get(nodes[k].up); return body.names[nodes[k].up]; };
  const legOf = j => { const [, side = ''] = (node.has(j) && /^([LR])(Thigh|Leg)$/.exec(holder(j))) || []; return side; };
  // cloth that is sewn to the legs themselves goes with them, under a coat or a cape: how far it stands off a leg beside a point of what lies over it
  const sewn = legs.map(b => (b.b < 0 ? [] : all.filter(p => p.cloth > 0.5 && legOf(p.main) === body.names[b.a][0]).map(p => {
    const [s, off] = beside(p.at, b), far = size(off);
    return { s, side: off.map(x => x / (far || 1)), over: far - thickAt(b, s) };
  }).filter(q => q.over > 0.1)));
  const underAt = (p, i, s, side) => {
    const near = legOf(p.main) ? [] : sewn[i].filter(q => Math.abs(q.s - s) < 1 && dot(q.side, side) > 0.5);
    return near.reduce((most, q) => Math.max(most, q.over), 0);
  };
  const sidesOf = p => legs.map((b, i) => {
    const [s, off] = beside(p.at, b), far = size(off), side = far > 0.1 ? off.map(x => x / far) : [0, 0, 0], out = outOf(own[p.main] ? p.main : list[0]);
    // for the seat it is the side of the whole body; and its halves are nothing to a skirt that hangs from the hips themselves, which does not turn against
    // them
    const faces = clamp((dot(b.b < 0 ? unit([p.at[0] - hips[0], 0, p.at[2] - hips[2]]) : side, out) + 0.1) / 0.5, 0, 1),
      hung = b.side && /^Hips$|Thigh|Leg/.test(holder(own[p.main] ? p.main : list[0]));
    // (layers keep their order: what is further out at rest stays a little further out)
    const more = Math.max(underAt(p, i, s, side), 0.06) + 0.12 * clamp(far - b.radius, 0, 2.5);
    return { side, far: far * 0.97, more, share: far > 0.1 && !hung ? faces : 0 };
  });

  // the cloth's own points, the middle of long edges and large faces, where a knee would come out unseen, and that of shorter ones as far as there is room
  // for more
  const wide = [], less = [], halve = (long, most, ids) => {
    if (long > most - EVEN) (long > most ? wide : less).push(between(ids.map(k => all[k])));
  };
  for (const [a, b] of edges) halve(gap(all[a].at, all[b].at), 1.2, [a, b]);
  for (const t of places.faces) halve(Math.max(gap(all[t[0]].at, all[t[1]].at), gap(all[t[1]].at, all[t[2]].at), gap(all[t[2]].at, all[t[0]].at)), 1.5, t);
  // spread as evenly as they go, but wider where the cloth is far from the legs (a cape, the plates over a skirt)
  const need = p => {
    const free = Math.min(Infinity, ...legs.map(b => {
      const v = sub(p.at, b.from), s = clamp(dot(v, b.dir), 0, b.long), thick = b.thick[Math.min(STAGES - 1, Math.floor(s / b.long * STAGES))];
      return thick ? size(sub(v, times(b.dir, s))) - thick : Infinity;
    }));
    return Math.max(FEWER, 1 / (1 + Math.max(0, free - 0.5)));
  };
  const mostly = p => p.cloth > 0.5, first = spread([...all.filter(mostly), ...wide.filter(mostly)], p => p.at, POINTS, 0.35, [], need);
  const points = spread(less.filter(mostly), p => p.at, POINTS, 0.35, first, need).map(p => {
    const point = pointOf(p);
    return { ...point, main: Math.max(0, point.parts.findIndex(q => q.node >= 0)), low: Math.min(FLOOR, p.at[1]), sides: sidesOf(p) };
  });
  const follows = (a, b) => loose[a] && loose[a].next === b;
  const across = edges.map(ids => ids.map(k => all[k])).filter(([a, b]) => (
    a.cloth + b.cloth > 1 && a.main !== b.main && !follows(a.main, b.main) && !follows(b.main, a.main)));
  const links = spread(across, ([a, b]) => a.at.map((v, k) => (v + b.at[k]) / 2), LINKS, 0.3).map(([a, b]) => (
    { a: pointOf(a), b: pointOf(b), most: Math.max(gap(a.at, b.at), 0.4) * STRETCH }));
  // what else of the body holds or moves some of it
  const moving = [...nodes.map(q => q.up), ...[...points, ...links.flatMap(({ a, b }) => [a, b])].flatMap(p => p.parts.map(q => q.joint))],
    others = [...new Set(moving)].filter(j => !node.has(j)).sort((a, b) => a - b);
  if (others.length > OTHERS) return null;
  return {
    least: body.gown < 100 ? body.gown / 100 : 0, stand: body.sides.map(({ foot }) => body.at(foot)[1]), hips: body.hips, high: hips[1],
    nodes, node, points, links, others: others.map(joint => ({ joint, place: sub(body.at(joint), hips) })),
    legs: legs.map(({ a, b, from, dir, thick, more, knee, long }) => (
      { a, b, dir, thick, more, knee, place: sub(b < 0 ? from : body.at(a), hips), long: b < 0 ? long : 0 })) };
}
/** the line of a strip that is the last of its chain: to where its cloth ends, where the joint that ends it lies aside of that (as in many) or on the
 *  strip's own */
function clothLine(body, { joint, arm }, all) {
  const own = all.filter(p => p.parts.some(([j, weight]) => j === joint && weight > 0.3)).map(p => p.at).sort((a, b) => a[1] - b[1]),
    low = own.slice(0, Math.ceil(own.length * 0.15));
  if (own.length < 6) return arm;
  const line = sub([0, 1, 2].map(k => low.reduce((sum, p) => sum + p[k] / low.length, 0)), body.at(joint)), long = size(line), is = size(arm);
  return long > 0.8 && (is < 0.4 * long || dot(line, arm) < 0.77 * long * is) ? line : arm;
}

module.exports = { PARTS, STAGES, WHOLE, clothOf };
