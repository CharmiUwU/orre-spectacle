'use strict';
// What a trainer carries: a bag, a cane, a rod, a book. In the files most of it lies at the wrist (the source's own motions put it into the hand), so it
// would hang on the arm here. In the battle motions it lies in the left hand, for the right one throws and points: a bar in the fist, a flat thing with its
// lower edge in the bent fingers, a sheet between fingers and thumb, a round thing as a ball, everything else where the file has it in the palm. For the
// dances and the great throw it is put away, both hands are needed there.
const { mul3, transpose3, apply3, RAD, I3, X, Y, Z, add, sub, times, dot, size, unit, mean, clamp, median, bounds, about } = require('./geometry.cjs');
const { holding } = require('./grasp.cjs');
const { barIn, fist, hook, pinch, around } = require('./around.cjs');
const { shapes } = require('./kit.cjs');

// by the name of the joint right on the hand: what hangs from a handle, what is a stick, a sheet, flat, round, a cup; what stays as it lies; what no hand
// can hold up
const KINDS = [
  ['hang', /^(Bag|Basket|Bucket|GuitarCase|Cane|Parasol|Shovel|_?Mic)/], ['bar', /^(Rod|Club|Flute|Pen|Wand|Baton|Vuvuzela|PaperFan)/],
  ['sheet', /^HandBook/], ['flat', /^(Note|Book|Tablet|Rotom|Phone|Pc|Binder|Case|Cap|Towel)/], ['ball', /^Matoma/], ['cup', /^Cup/],
  ['own', /^Cameras/], ['away', /^Barbell/]];
const LOOSE = /chain|ribbon|line|tassel|string|cord|strap|hook/i;       // what dangles from it is not its form
// along the hand, from the wrist (0) to the knuckles (1): a handle in the palm, the lower edge of a flat thing in the bent fingers, the upper one of a
// sheet under the thumb
const GRIP = 0.86, EDGE = 1.2, TOP = 0.7;
const FLIP = [1, 0, 0, 0, -1, 0, 0, 0, 1], FLIP_SIDE = [1, 0, 0, 0, 1, 0, 0, 0, -1];

/** the joints on the hands that are things: [{ joint, side: whose hand it lies in, name, kind }] */
function thingsOf(body) {
  const used = new Set(body.target.draw.flatMap(({ parts }) => parts.map(part => part.joint))),
    far = (j, i) => size(sub(body.at(j), body.at(body.sides[i].hand)));
  return body.names.flatMap((name, joint) => {
    const plain = (name || '').replace(/^[LR]_?(?=[A-Z_])/, ''), onHand = body.sides.some(({ hand }) => hand === body.parents[joint]),
      [kind] = (onHand && KINDS.find(([, names]) => names.test(plain))) || [];
    if (!kind || !body.below([joint]).some((on, j) => on && used.has(j))) return [];
    // (all of them hang on the left hand; where they lie tells whose they were)
    return [{ joint, side: far(joint, 0) <= far(joint, 1) ? 0 : 1, name: plain, kind }];
  });
}

/** places all over the thing's surface no further apart than `step`, and the corners of its triangles, in the hand's axes */
function surfaceOf(body, on, into, step) {
  const own = body.points.map(({ at, parts }) => (parts.reduce((sum, part) => sum + (on[part.joint] ? part.weight : 0), 0) > 0.5 ? into(at) : null)),
    places = [];
  for (const triangle of body.triangles) {
    const [a, b, c] = triangle.map(i => own[i]);
    if (!a || !b || !c) continue;
    const n = clamp(Math.ceil(Math.max(size(sub(b, a)), size(sub(c, a)), size(sub(c, b))) / step), 1, 40);
    for (let i = 0; i <= n; i++) for (let k = 0; i + k <= n; k++) places.push(a.map((v, q) => v + (b[q] - v) * i / n + (c[q] - v) * k / n));
  }
  return { places, corners: own.filter(Boolean) };
}

/** Where a thing is held, in the axes of the hand it lies in: { kind, at, radius: half its thickness there, turn: how it is turned in the palm, side: which
 *  way it looks } */
function holdOf({ kind, name }, places, corners, at, long) {
  const extent = bounds(corners), [low, high] = extent[1];
  let radius = 0.1 * long;
  if (kind === 'hang' || kind === 'bar') {
    // which way the handle runs at the hand: across it, as a fist holds it, or along it, then the thing is turned
    const near = places.filter(p => size(sub(p, at)) < 0.55 * long), middle = near.length > 8 ? mean(near) : at;
    const spread = k => Math.sqrt(near.reduce((sum, p) => sum + (p[k] - middle[k]) ** 2, 0) / near.length),
      along = kind === 'hang' && near.length > 8 && spread(0) > 1.5 * spread(2);
    const [across, run] = along ? [2, 0] : [0, 2], off = p => Math.hypot(p[across] - at[across], p[1] - at[1]);
    const slice = places.filter(p => Math.abs(p[run] - at[run]) < 0.2 * long && off(p) < 0.45 * long);
    if (slice.length > 4) {
      const centre = mean(slice);
      at = [0, 1, 2].map(k => (k === run ? at : centre)[k]);
      radius = clamp(median(slice.map(off)), 0.05 * long, 0.4 * long);
    }
    return { kind, at, radius, turn: along ? about(Y, -90 * RAD) : I3, side: FLIP };
  }
  if (kind === 'flat') {                                                // (a watch and a book lie on their flat side, a phone along the hand)
    const thin = extent[2][1] - extent[2][0] < 0.6 * (high - low), turn = thin ? about(X, 90 * RAD) : /^(Rotom|Phone)/.test(name) ? about(Y, 90 * RAD) : I3;
    return { kind: extent[0][0] > 0.4 * long ? 'sheet' : kind, at, radius, turn, side: FLIP_SIDE };
  }
  if (kind === 'ball') {
    at = extent.map(([a, b]) => (a + b) / 2);
    return { kind, at, radius: median(places.map(p => size(sub(p, at)))), turn: I3, side: FLIP };
  }
  if (kind === 'cup') {
    const lid = places.filter(p => p[1] > high - 0.35 * long);
    at = mean(lid);
    return { kind, at, radius: median(lid.map(p => Math.hypot(p[0] - at[0], p[2] - at[2]))) * 1.05, turn: about(Z, 90 * RAD), side: FLIP };
  }
  return { kind, at, radius, turn: I3, side: FLIP_SIDE };
}

/** where most of a thing ends along x: a spike or a string that goes on is not its edge */
function edgeOf(cloud, long) {
  const all = cloud.map(p => p[0]).sort((a, b) => a - b);
  return Math.min(all[all.length - 1], all[Math.floor(all.length * 0.93)] + 0.12 * long);
}
/** a flat thing in a hand: its lower edge in the fingers, its upper end off the forearm. { shape, to: where it is held, from: which place of it lies there,
 *  lean } */
function flatIn(h, cloud) {
  const l = h.long, low = edgeOf(cloud, l), [[far], [y0, y1], [z0, z1]] = bounds(cloud), thick = y1 - y0, edge = EDGE * l,
    skin = h.skin.points.filter(p => p.main < 0).map(p => p.at);
  const palm = Math.max(...skin.filter(p => p[0] > 0.1 * l && p[0] < l && Math.abs(p[2]) < 0.45 * l).map(p => -p[1]));
  const lean = Math.max(0, ...skin.filter(p => p[0] < 0 && edge - p[0] < low - far).map(p => Math.atan2(-p[1] - palm, edge - p[0])));
  return {
    shape: hook(h, edge, -palm - thick / 2, thick / 2), to: [edge, -palm, 0.05 * l],
    from: [low, (y1 + y0) / 2 + thick / 2, (z1 + z0) / 2], lean: Math.min(lean, 0.4) };
}
/** a sheet in a hand: it turns about the thumb */
function sheetIn(h, cloud, at) {
  const l = h.long, to = [at[0] + Math.max(0, TOP * l - Math.min(...cloud.map(p => p[0] + at[0]))), at[1], at[2]], placed = cloud.map(p => add(p, to));
  const here = placed.filter(p => Math.abs(p[0] - l) < 0.2 * l && Math.abs(p[2]) < 0.3 * l), thumb = [l, here.length ? mean(here)[1] : to[1], 0.1 * l];
  return { shape: pinch(h, placed), to: thumb, from: sub(thumb, to) };
}
/** the left hand's fingers on a thing and where in that hand it lies; cloud: its places from where it is held */
function gripOf(h, { kind, at, radius }, cloud, scale) {
  if (kind === 'hang' || kind === 'bar') { const to = barIn(h, GRIP * h.long, radius); return { shape: fist(h, to, radius), to }; }
  if (kind === 'ball' || kind === 'cup') { const { turns, centre } = holding(h, shapes.grip, radius); return { shape: turns, to: centre }; }
  if (kind === 'flat') return flatIn(h, cloud);
  if (kind === 'sheet') return sheetIn(h, cloud, times(at, scale));
  const to = times(at, scale);
  return { shape: around(h, cloud.map(p => add(p, to))), to };
}

/** What is carried and how. Always { all: the joints of all things, tops: of the one in the hand, away: of those put away }; with `hand` (the left hand's
 *  joint) there is one in the hand: h: that hand, shape: its fingers, kind, stand: does it stand on the floor?, to: where it is held, own, turn, at: how
 *  its joints lie there, weight: its middle, hull, spots: places on it, along: the way it is longest */
function carried(body, hands) {
  const things = thingsOf(body), all = things.map(q => q.joint), right = things.filter(q => q.side && q.kind !== 'away'),
    own = right.length ? right : things.filter(q => q.kind !== 'away');
  const none = { all, tops: [], away: all }, [thing] = own, tops = own.map(q => q.joint), h = thing && hands[thing.side], left = hands[0];
  if (!h || !left || left.fixed) return none;
  const on = body.below(tops), dangles = body.below(body.names.flatMap((name, j) => (on[j] && LOOSE.test(name) ? [j] : []))), { long } = h;
  const { places, corners } = surfaceOf(body, on.map((v, j) => v && !dangles[j]), h.into, 0.05 * long), scale = left.long / long;
  if (corners.length < 8) return none;
  const grip = body.names.findIndex((name, j) => name === 'Grip' && on[j]),
    hold = holdOf(thing, places, corners, h.into(body.at(grip >= 0 ? grip : thing.joint)), long);
  if (thing.side === 0) hold.side = I3;
  hold.radius *= scale;
  const lay = v => apply3(hold.turn, apply3(hold.side, sub(v, hold.at))).map(x => x * scale),
    { shape, to, from, lean } = gripOf(left, hold, places.map(lay), scale);
  // everything about the grip: the thing's own rest as the left hand's axes have it there
  const spin = lean ? about(Z, lean) : I3, based = v => { const p = lay(v); return from ? apply3(spin, sub(p, from)) : p; },
    spots = thinned(places.map(based), 160);
  return {
    all, tops, away: all.filter(j => !tops.includes(j)), hand: left.hand, h: left, shape, kind: hold.kind, stand: /^_?Mic/.test(thing.name), to,
    own: tops.map(j => body.turns[j]), at: tops.map(j => based(h.into(body.at(j)))),
    turn: mul3(spin, mul3(hold.turn, mul3(hold.side, mul3(thing.side === 0 ? I3 : FLIP, transpose3(h.axes))))),
    weight: mean(places.map(based)), hull: hullOf(corners.map(based)), spots, along: longest(spots) };
}
/** the way a thing is longest */
function longest(places) {
  let far = 0, line = X;
  for (const a of places) for (const b of places) { const v = sub(b, a), l = size(v); if (l > far) { far = l; line = v; } }
  return unit(line);
}
/** some places spread over all of it: each the furthest from those before */
function thinned(places, count) {
  const out = [places[0]], far = places.map(p => size(sub(p, out[0])));
  while (out.length < count) {
    let k = 0;
    far.forEach((v, i) => { if (v > far[k]) k = i; });
    if (far[k] < 0.05) break;
    out.push(places[k]);
    places.forEach((p, i) => { far[i] = Math.min(far[i], size(sub(p, places[k]))); });
  }
  return out;
}
/** the furthest points in all directions */
function hullOf(points) {
  const out = new Set();
  for (let i = 0; i < 9; i++) for (let k = 0; k < 16; k++) {
    const a = i / 8 * Math.PI, b = k / 8 * Math.PI, way = [Math.sin(a) * Math.cos(b), Math.cos(a), Math.sin(a) * Math.sin(b)];
    out.add(points.reduce((most, p) => (dot(p, way) > dot(most, way) ? p : most)));
  }
  return [...out];
}

module.exports = { thingsOf, carried };
