'use strict';
// Skirts, coats, capes and long hair over the legs, strip by strip. A few points of the cloth each joint moves, and the side of every thigh and shin each
// lies on at rest: the leg carries that side along as it swings, so the cloth in front of a thigh ends up on top of it when it is raised. Strips that are
// sewn side by side pull each other along.
const { mul3, apply3, turnBetween, sub, times, dot, cross, size, unit, clamp, about, axisAngle } = require('./geometry.cjs');

const FLOOR = 0.15, POINTS = 12;
// (usual thickness; how much further it goes: the heel)
const LEGS = [['LThigh', 'LLeg', 0.8, 0.1], ['LLeg', 'LFoot', 0.6, 0.9], ['RThigh', 'RLeg', 0.8, 0.1], ['RLeg', 'RFoot', 0.6, 0.9]];
const ALONG_WITH = 0.7;                                                 // how much a strip takes of the turn of the one beside it

/** thighs and shins as cloth has to stay off them: [{ a, b: their joints, from, dir: their line, radius, more: how much further they go }] */
function legsOf(body) {
  return LEGS.map(([a, b, usual, more]) => {
    const from = body.at(body.find(a)), line = sub(body.at(body.find(b)), from), square = dot(line, line);
    const thick = (body.flesh.get(body.find(a)) || []).flatMap(p => {
      const v = sub(p, from), s = dot(v, line) / square;
      return s > 0.15 && s < 0.9 ? [size(sub(v, times(line, s)))] : [];
    }).sort((x, y) => x - y);
    const radius = thick.length > 8 ? clamp(thick[Math.floor(thick.length * 0.7)], 0.35, 1.5) : usual;
    return { a: body.find(a), b: body.find(b), from, dir: unit(line), more, radius };
  });
}

/** Gives what hangs over the legs (hangingOf) its cloth: points: [{ at: from the joint, low: how far down it may come, sides: for each leg { side, room }
 *  }], out: the way it folds, beside: [{ j, share }]: the strips sewn beside it. Gives the legs back. */
function coverLegs(body, loose) {
  const legs = legsOf(body), hips = body.at(body.hips);
  loose.forEach((h, j) => {
    if (!h || h.swing || !(/Hips|Spine0|Thigh|Leg/.test(h.top) || body.at(h.next)[1] < hips[1] + 0.5)) return;      // (capes and long hair too)
    // (what lies above the joint goes in when the cloth folds out)
    const o = body.at(j), own = (body.flesh.get(j) || []).filter(p => size(sub(p, o)) > 0.3 && p[1] < o[1] + 0.1), picked = [body.at(h.next)];
    while (picked.length < POINTS && own.length) {                      // the one furthest from those already picked
      let best = -1, far = 0.25;
      own.forEach((p, i) => { const d = Math.min(...picked.map(q => size(sub(p, q)))); if (d > far) { far = d; best = i; } });
      if (best < 0) break;
      picked.push(own[best]);
    }
    h.most = Math.max(h.most, 1.6);
    h.out = outward(own.length > 3 ? picked.slice(1) : picked, hips);
    h.points = picked.map(p => ({ at: sub(p, o), low: Math.min(FLOOR, p[1]), sides: legs.map(leg => {
      const v = sub(p, leg.from), off = sub(v, times(leg.dir, dot(v, leg.dir))), far = size(off);
      return far > 0.1 ? { side: off.map(x => x / far), room: Math.min(leg.radius * 1.08 + 0.06, far * 0.97) } : { side: [0, 0, 0], room: 0 };
    }) }));
  });
  const sheets = sheetsOf(body, loose);
  for (const sheet of sheets) {
    // when a sheet is open (a cape, coat tails) all its strips fold the same way, or they would run into each other; a skirt all around folds outward
    const sum = sheet.reduce((s, j) => s.map((v, k) => v + loose[j].out[k] / sheet.length), [0, 0, 0]), even = size(sum),
      same = clamp((even - 0.5) / 0.3, 0, 1);
    if (same) for (const j of sheet) loose[j].out = unit(loose[j].out.map((v, k) => v * (1 - same) + sum[k] / even * same));
  }
  for (const sheet of sheets) {
    const above = sheet.map(j => body.parents[j]), chain = above.filter(j => !sheet.includes(j)).length === 1 && new Set(above).size === above.length;
    for (const j of sheet) for (const p of loose[j].points) p.sides.forEach((s, i) => {
      if (s.room <= 0) return;
      const v = sub(p.at.map((x, k) => x + body.at(j)[k]), legs[i].from), { out } = loose[j];
      if (chain && Math.abs(out[0]) > 0.5) { s.side = [Math.sign(v[0]), 0, 0]; s.room = Math.min(s.room, Math.abs(v[0]) * 0.97); return; }
      s.room *= clamp((dot(s.side, out) - 0.2) / 0.5, 0, 1);            // (what lies across the leg is lifted, what runs past it is not)
    });
  }
  sewBeside(body, loose);
  return legs;
}
/** the joints with cloth in groups whose strips are sewn into one sheet */
function sheetsOf({ target }, loose) {
  const root = loose.map((_, j) => j), find = j => (root[j] === j ? j : (root[j] = find(root[j]))), sheets = new Map();
  for (const { parts } of target.draw) {
    const on = parts.filter(part => part.weight > 0.1 && loose[part.joint] && loose[part.joint].points).map(part => part.joint);
    for (const j of on) root[find(j)] = find(on[0]);
  }
  loose.forEach((h, j) => {
    if (!h || !h.points) return;
    const k = find(j);
    if (!sheets.has(k)) sheets.set(k, []);
    sheets.get(k).push(j);
  });
  return [...sheets.values()];
}
/** When a knee lifts one strip, those sewn beside it come along in part, or the cloth between them would be stretched and the knee come through it; less
 *  for one that faces another way, none for the one across. */
function sewBeside({ target, parents }, loose) {
  const depth = j => { let d = 0; for (let k = parents[j]; k >= 0 && loose[k]; k = parents[k]) d++; return d; };
  const above = (a, b) => { for (let k = parents[b]; k >= 0; k = parents[k]) if (k === a) return true; return false; };
  const cloth = target.draw.map(({ parts }) => parts.filter(part => part.weight > 0.02 && loose[part.joint] && loose[part.joint].points)),
    sewn = new Map(), all = new Map();
  for (const shape of target.shapes) for (let i = 0; i + 2 < shape.index.length; i += 3) for (const [a, b] of [[0, 1], [1, 2], [2, 0]]) {
    for (const p of cloth[shape.drawIndex[shape.index[i + a]]]) for (const q of cloth[shape.drawIndex[shape.index[i + b]]]) {
      const s = p.weight * q.weight, key = Math.min(p.joint, q.joint) * 4096 + Math.max(p.joint, q.joint);
      all.set(p.joint, (all.get(p.joint) || 0) + s);
      all.set(q.joint, (all.get(q.joint) || 0) + s);
      if (p.joint !== q.joint) sewn.set(key, (sewn.get(key) || 0) + s);
    }
  }
  for (const h of loose) if (h) h.beside = [];
  for (const [key, s] of sewn) {
    const a = Math.floor(key / 4096), b = key % 4096;
    if (depth(a) !== depth(b) || above(a, b) || above(b, a)) continue;
    const share = ALONG_WITH * clamp((1 + dot(loose[a].out, loose[b].out)) / 1.7, 0, 1);
    if (share < 0.1) continue;
    if (s > 0.03 * all.get(a)) loose[a].beside.push({ j: b, share });
    if (s > 0.03 * all.get(b)) loose[b].beside.push({ j: a, share });
  }
  for (const h of loose) if (h) h.beside.sort((x, y) => x.j - y.j).splice(4);
}
/** The side a sheet of cloth folds to: square to the plane its own points make (its joint is often elsewhere), away from the body; what is no sheet folds
 *  straight away from the body. */
function outward(points, hips) {
  const n = points.length, middle = points.reduce((s, p) => s.map((v, k) => v + p[k] / n), [0, 0, 0]),
    from = [middle[0] - hips[0], 0, middle[2] - hips[2]], away = size(from) < 0.3 ? [0, 0, -1] : unit(from);
  if (n < 4) return away;
  const widest = (list, way) => {                                       // the way they are spread most, and how much
    for (let i = 0; i < 60; i++) {
      const v = list.reduce((s, p) => { const c = dot(p, way); return s.map((x, k) => x + p[k] * c); }, [0, 0, 0]);
      if (size(v) < 1e-9) return [way, 0];
      way = unit(v);
    }
    return [way, list.reduce((s, p) => s + dot(p, way) ** 2, 0) / n];
  };
  const off = points.map(p => sub(p, middle)), [e1] = widest(off, unit([0.1, 1, 0.13])), rest = off.map(p => sub(p, times(e1, dot(p, e1))));
  const [e2, wide] = widest(rest, unit(cross(e1, away))), out = unit(cross(e1, e2)), thick = rest.reduce((s, p) => s + dot(p, out) ** 2, 0) / n,
    side = dot(out, away);
  if (wide < 0.05 || thick > wide / 3 || Math.abs(side) < 0.2) return away;
  return side < 0 ? times(out, -1) : out;
}

/** How far each strip is turned from the way it hangs (axis times angle) once those beside it have pulled at it; lifted: what each turned by itself. null:
 *  no further than that */
function pulled(loose, lifted) {
  const start = loose.map((h, j) => { if (!h || !h.points || !lifted[j]) return null; const [axis, angle] = axisAngle(lifted[j]); return times(axis, angle); });
  let own = start;
  for (let round = 0; round < 3; round++) {
    const last = own;
    own = last.map((v, j) => {
      if (!v) return v;
      let most = 0.01, by = null;
      for (const { j: k, share } of loose[j].beside) {
        const angle = last[k] ? size(last[k]) : 0;
        if (angle < 0.02) continue;
        const need = share * angle - dot(v, last[k]) / angle;
        if (need > most) { most = need; by = last[k].map(x => x / angle); }
      }
      return by ? v.map((x, k) => x + by[k] * most) : v;
    });
  }
  return own.map((v, j) => (v && size(sub(v, start[j])) > 0.01 ? v : null));
}

/** The joint's turn after its cloth is out of the legs and above the floor. Cloth only folds outward, about the level line in its sheet: turned any other
 *  way a strip would run across the one beside it. from: where the joint is, turn: its turn so far */
function coverTurn(h, legs, { body, turned, placed }, from, turn) {
  const hips = turned[body.hips], now = legs.map(leg => {
    const line = sub(placed[leg.b], placed[leg.a]), long = size(line), dir = line.map(v => v / long);
    return { from: placed[leg.a], dir, long, carry: mul3(turnBetween(apply3(hips, leg.dir), dir), hips), radius: leg.radius, more: leg.more };
  });
  for (let round = 0; round < 8; round++) {
    const n = apply3(turn, h.out), flat = Math.hypot(n[0], n[2]);
    if (flat < 0.1) break;
    const x = n[0] / flat, z = n[2] / flat, fold = Math.max(0, ...h.points.map(p => foldOf(p, now, from, apply3(turn, p.at), x, z)));
    if (fold < 0.005) break;
    turn = mul3(about([-z, 0, x], Math.min(0.45, fold)), turn);
  }
  return turn;
}
/** how far a strip has to fold for one of its points; r: the point from the joint, x, z: the level way out of the sheet */
function foldOf(p, legs, from, r, x, z) {
  // (now: its angle from straight down)
  const out = r[0] * x + r[2] * z, reach = Math.hypot(r[1], out), now = Math.atan2(out, -r[1]), room = Math.max(0, from[1] - p.low);
  let fold = 0;
  if (reach < 0.15) return fold;
  if (-r[1] > room + 0.01) fold = Math.max(fold, Math.acos(Math.min(1, room / reach)) - now);
  legs.forEach((leg, i) => {
    const side = p.sides[i];
    if (side.room <= 0) return;
    const v = [r[0] + from[0] - leg.from[0], r[1] + from[1] - leg.from[1], r[2] + from[2] - leg.from[2]], s = dot(v, leg.dir);
    if (s < -0.1 || s > leg.long + leg.more) return;
    const o = apply3(leg.carry, side.side), off = v.map((q, k) => q - leg.dir[k] * s), up = dot(off, o),
      aside = size(off.map((q, k) => q - o[k] * up)) / (leg.radius * 1.5);
    if (aside >= 1) return;
    const deep = side.room * Math.sqrt(1 - aside * aside) - up, a = o[0] * x + o[2] * z, lever = Math.hypot(o[1], a) * reach;
    if (deep < 0.02 || lever < 0.15) return;
    let way = Math.atan2(a, -o[1]) - now;
    if (way > Math.PI) way -= 2 * Math.PI;
    if (way < -2.2) way += 2 * Math.PI;
    if (way <= 0) return;                                               // (further round than that: over the outside)
    // (no further than along the leg: what is sewn on closer than the cloth is thick never gets clear)
    fold = Math.max(fold, Math.min(way - Math.acos(Math.min(1, Math.cos(way) + deep / lever)), Math.max(0, way - Math.PI / 2) + 0.25));
  });
  return fold;
}

module.exports = { FLOOR, coverLegs, pulled, coverTurn };
