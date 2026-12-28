'use strict';
// Skirts and coats laid over the legs (cloth.cjs says what takes part). The lower body goes from standing to its pose in a few steps, and at each step the
// strips hang down again as far as the legs, the floor and the strips sewn beside them let them. The game lays the same cloth by itself in the dances and
// the Dynamax throw (host/xd_drape.inc): both have to stay the same.
const { mul3, transpose3, apply3, turnBetween, Y, sub, size, unit, clamp, about, axisAngle, part } = require('./geometry.cjs');
const { STAGES, WHOLE } = require('./cloth.cjs');

const STEPS = 12, ROUNDS = 4, LAST = 10;                                // steps to the pose, rounds in each, more at the end
const FALL = 0.3, DROP = 0.3;                                           // how much of its way a strip falls back in a round, and how fast at most
const PULL = 0.5, SLACK = 0.15, INWARD = -0.5, CAP = 1.2, CLEAR = 1.8, LIFT = 2, LOOSE = 0.4, WIDER = 0.4, BULGE = 0.05, STRAIGHT = 0.15, BENT = 0.5,
  SEAM = 0.1, LEVEL = 0.5;
const length = (x, y, z) => Math.sqrt(x * x + y * y + z * z);

/** The strips while they are laid: X: where each begins, E: where it ends, which is where the next one begins; S: where it is sewn on, D: how far it is
 *  lifted off there, as cloth is by a raised thigh: a strip that only turned would stay in it there; B: how it would hang by itself; R, P: turn and place
 *  of every joint. What does not hang, the stiff ring of a short skirt, is only moved that way and does not turn on its own. */
class Strips {
  constructor({ nodes, node }) {
    const none = () => nodes.map(() => [0, 0, 0]);
    Object.assign(this, { nodes, R: [], P: [], B: [], X: none(), E: none(), D: none(), S: none(), steep: 1 });
    this.long = nodes.map(q => size(q.arm));
    this.stiff = nodes.map((q, k) => q.arm[1] > -LEVEL * this.long[k]);
    this.above = nodes.map(q => (node.has(q.up) ? node.get(q.up) : -1));
    this.lead = nodes.map((q, k) => this.above[k] >= 0 && nodes[this.above[k]].next === q.joint);      // (does it go on where the one above ends?)
    this.follow = nodes.map(q => nodes.findIndex(other => other.joint === q.next));
  }
  /** where a point is, moved by its joints; written into p */
  spot(parts, p) {
    const { R, P, X, E } = this;
    let x = 0, y = 0, z = 0;
    for (let i = 0; i < parts.length; i++) {
      const { joint, node: q, weight, along, from } = parts[i], r = R[joint], o = q < 0 ? P[joint] : X[q], e = q < 0 ? o : E[q], a = from[0], b = from[1],
        c = from[2];
      x += weight * (o[0] + (e[0] - o[0]) * along + r[0] * a + r[3] * b + r[6] * c);
      y += weight * (o[1] + (e[1] - o[1]) * along + r[1] * a + r[4] * b + r[7] * c);
      z += weight * (o[2] + (e[2] - o[2]) * along + r[2] * a + r[5] * b + r[8] * c);
    }
    p[0] = x; p[1] = y; p[2] = z;
    return p;
  }
  /** how firmly a point is held: it is moved by the beginnings and ends of its strips, each as much as it carries of it */
  hold(point) {
    if (point.held === undefined) point.held = point.parts.reduce((sum, { node: k, weight, along }) => {
      if (k < 0) return sum;
      const a = weight * (this.stiff[k] ? 1 : 1 - along), b = weight - a;
      return sum + (a * a + b * b);
    }, 0);
    return point.held;
  }
  /** a point moved, by a share of the way; leg, room: what it is pushed off. A strip that is well clear of the leg goes no further for what hangs between
   *  it and one on the other side */
  move(parts, x, y, z, all, leg = null, room = 0) {
    const { X, E, D, stiff, lead, above } = this;
    for (let i = 0; i < parts.length; i++) {
      const { node: k, weight, along } = parts[i];
      if (k < 0) continue;
      const e = E[k];
      let share = all;
      if (leg) {
        const o = X[k], f = leg.from, g = leg.dir, a = o[0] + (e[0] - o[0]) * along - f[0], b = o[1] + (e[1] - o[1]) * along - f[1],
          c = o[2] + (e[2] - o[2]) * along - f[2], q = a * g[0] + b * g[1] + c * g[2];
        share *= clamp((room + CLEAR - length(a - g[0] * q, b - g[1] * q, c - g[2] * q)) / 0.5, 0, 1);
      }
      const a = weight * (stiff[k] ? 1 : 1 - along) * share, b = weight * share - a, top = lead[k] ? E[above[k]] : D[k];
      top[0] += x * a; top[1] += y * a; top[2] += z * a;
      e[0] += x * b; e[1] += y * b; e[2] += z * b;
    }
  }
  /** a strip is lifted up and outward only: drawn down or in it would bare what it covers */
  limitLift(k) {
    const { D } = this, out = apply3(this.B[k], this.nodes[k].out), wide = Math.hypot(out[0], out[2]),
      inward = wide > 0.1 ? Math.min(0, (D[k][0] * out[0] + D[k][2] * out[2]) / wide) : 0;
    if (inward) { D[k][0] -= out[0] / wide * inward; D[k][2] -= out[2] / wide * inward; }
    D[k][1] = Math.max(0, D[k][1]);
    const far = size(D[k]);
    if (far > LIFT) D[k] = D[k].map(v => v * LIFT / far);
  }
  /** beginnings, ends and turns brought together again, each strip as long as it is */
  place() {
    const { nodes, R, P, B, X, E, D, S, long, stiff, above, lead, steep } = this;
    nodes.forEach((q, k) => {
      if (lead[k]) X[k] = E[above[k]];
      else {
        if (above[k] >= 0) S[k] = apply3(R[q.up], q.first).map((v, i) => v + X[above[k]][i]);
        this.limitLift(k);
        X[k] = S[k].map((v, i) => v + D[k][i]);
      }
      P[q.joint] = X[k];
      if (stiff[k]) {
        const a = apply3(B[k], q.arm);
        for (let i = 0; i < 3; i++) E[k][i] = X[k][i] + a[i];
        R[q.joint] = B[k];
        return;
      }
      // (nothing holds it up any steeper than the legs lie, and on the wrong side of its body it hangs)
      let line = unit(sub(E[k], X[k]));
      const flat = Math.hypot(line[0], line[2]) || 1, out = apply3(B[k], q.out), wide = Math.hypot(out[0], out[2]) || 1;
      const inward = clamp(-(line[0] * out[0] + line[2] * out[2]) / (flat * wide) / 0.5, 0, 1), most = steep + (INWARD - steep) * inward;
      if (line[1] > most) { const s = Math.sqrt(1 - most * most) / flat; line = [line[0] * s, most, line[2] * s]; }
      for (let i = 0; i < 3; i++) E[k][i] = X[k][i] + line[i] * long[k];
      R[q.joint] = mul3(turnBetween(unit(apply3(B[k], q.arm)), line), B[k]);
    });
  }
  /** each strip hung from its joint again for the next step; yaw: which way the body looks */
  hangOn(yaw, first) {
    const { nodes, R, P, B, X, E, D, S, above, lead, follow } = this, was = X.map(v => [...v]);
    nodes.forEach((q, k) => {
      const up = above[k] >= 0 ? B[above[k]] : R[q.up];
      B[k] = mul3(part(mul3(yaw, transpose3(up)), q.share), up);
      if (above[k] < 0) {
        S[k] = apply3(R[q.up], q.first).map((v, i) => v + P[q.up][i]);
        X[k] = S[k].map((v, i) => v + D[k][i]);
        if (!first) for (let c = k; c >= 0; c = follow[c]) for (let i = 0; i < 3; i++) E[c][i] += X[k][i] - was[k][i];
      }
      if (first) {
        if (above[k] >= 0) X[k] = lead[k] ? E[above[k]] : apply3(B[above[k]], q.first).map((v, i) => v + X[above[k]][i]);
        const a = apply3(B[k], q.arm);
        E[k] = X[k].map((v, i) => v + a[i]);
      }
    });
    this.place();
  }
  /** down again, no faster than the legs can hold it up; down: how much of it, less and less at the end */
  fall(down) {
    const { nodes, B, X, E, D, long } = this;
    nodes.forEach((q, k) => {
      const a = apply3(B[k], q.arm), by = [0, 1, 2].map(i => (X[k][i] + a[i] - E[k][i]) * FALL), far = size(by),
        most = Math.min(1, DROP * long[k] / 5 / (far || 1)) * down;
      for (let i = 0; i < 3; i++) { E[k][i] += by[i] * most; D[k][i] *= 1 - FALL * down; }
    });
    this.place();
  }
}

/** The body on its way from standing (t = 0) to its pose (1) */
class Way {
  constructor(cloth, turned, placed, heading) {
    this.cloth = cloth;
    this.yaw = about(Y, heading);
    this.spot = placed[cloth.hips];
    const back = transpose3(turned[cloth.hips]);
    [this.axis, this.tilt] = axisAngle(mul3(turned[cloth.hips], transpose3(this.yaw)));
    this.swing = cloth.legs.map(b => {
      if (b.b < 0) return { long: b.long, turn: [[1, 0, 0], 0] };
      const line = sub(placed[b.b], placed[b.a]);
      return { long: size(line), turn: axisAngle(turnBetween(b.dir, unit(apply3(back, line)))) };
    });
    this.others = cloth.others.map(q => ({ turn: axisAngle(mul3(back, turned[q.joint])), place: apply3(back, sub(placed[q.joint], this.spot)) }));
    // how far each leg is bent, and the seat's halves as their thighs
    this.bent = cloth.legs.map(({ b, knee }, i) => {
      if (b < 0) return b === WHOLE ? 0 : this.swing[-1 - b].turn[1];
      return Math.max(this.swing[i].turn[1], knee ? this.swing[i - 1].turn[1] : 0);
    });
  }
  /** turns and places of the joints the strips hang on, written into R and P; gives the legs: { turn, dir, from } */
  at(t, R, P) {
    const { cloth: { others, legs, high }, spot, swing } = this, whole = mul3(about(this.axis, this.tilt * t), this.yaw),
      hips = [spot[0], high + (spot[1] - high) * t, spot[2]];
    const put = v => apply3(whole, v).map((x, k) => x + hips[k]);
    others.forEach((q, i) => {
      const { turn: [axis, angle], place } = this.others[i];
      R[q.joint] = mul3(whole, about(axis, angle * t));
      P[q.joint] = put(q.place.map((v, k) => v + (place[k] - v) * t));
    });
    const now = legs.map(({ dir, place }, i) => {
      const [axis, angle] = swing[i].turn, turn = mul3(whole, about(axis, angle * t));
      return { turn, dir: apply3(turn, dir), from: put(place) };
    });
    legs.forEach((b, i) => { if (b.knee) now[i].from = now[i - 1].from.map((v, k) => v + now[i - 1].dir[k] * swing[i - 1].long); });
    return now;
  }
}

/** a point of the cloth pushed off one leg; v: where it is (moved along), push: the share of the way its strips take */
function offLeg(strips, way, legs, now, p, i, v, push, t) {
  const side = p.sides[i], { knee, b, thick, more } = legs[i], leg = now[i];
  if (side.share <= 0) return;
  const f = leg.from, d = leg.dir, w0 = v[0] - f[0], w1 = v[1] - f[1], w2 = v[2] - f[2], along = w0 * d[0] + w1 * d[1] + w2 * d[2],
    whole = way.swing[i].long + more;
  if (along < (knee ? -CAP : 0) || along > whole) return;               // (a bent knee is round: over it the distance is that from the joint)
  const s = Math.max(0, along), at = clamp(s / whole * STAGES - 0.5, 0, STAGES - 1), k0 = Math.floor(at), k1 = Math.min(STAGES - 1, k0 + 1),
    r = thick[k0] + (thick[k1] - thick[k0]) * (at - k0);
  if (r < 0.1) return;
  // (no further off than it is from a leg that hangs down, a little more from a bent one; and nothing right at the hip, where both are sewn on)
  const wide = side.far * (1 + (b < 0 ? BULGE : WIDER) * clamp((way.bent[i] * t - STRAIGHT) / BENT, 0, 1));
  const room = Math.min(r * 1.05 + side.more + LOOSE, wide) * side.share * (knee || b < 0 ? 1 : Math.min(1, s / (SEAM * way.swing[i].long)));
  // (while it is still on its own side of the leg it is pushed straight out and may slide round; what comes near the other side is held back)
  const T = leg.turn, a = side.side, o0 = T[0] * a[0] + T[3] * a[1] + T[6] * a[2], o1 = T[1] * a[0] + T[4] * a[1] + T[7] * a[2],
    o2 = T[2] * a[0] + T[5] * a[1] + T[8] * a[2];
  const c0 = w0 - d[0] * s, c1 = w1 - d[1] * s, c2 = w2 - d[2] * s, up = c0 * o0 + c1 * o1 + c2 * o2, far = length(c0, c1, c2);
  const free = clamp((up / (far + 0.01) - 0.1) / 0.5, 0, 1) * Math.min(1, far / (0.4 * room + 0.01));
  if (free === 1 && far >= room) return;
  const aside = length(c0 - o0 * up, c1 - o1 * up, c2 - o2 * up) / (r * 1.5);
  // (what has come out on the other side of the leg is not in it)
  const over = aside < 1 ? (room * Math.sqrt(1 - aside * aside) - up) * clamp((up + 1.3 * r) / (0.4 * r), 0, 1) : 0;
  const deep = free * (room - far) + (1 - free) * over;
  if (deep <= 0) return;
  let y0 = o0 * (1 - free) + (free ? c0 / far * free : 0), y1 = o1 * (1 - free) + (free ? c1 / far * free : 0),
    y2 = o2 * (1 - free) + (free ? c2 / far * free : 0);
  const l = length(y0, y1, y2) || 1;
  y0 /= l; y1 /= l; y2 /= l;
  // (cloth is not pushed up along itself, as a stick would be: it turns away, and lies down on the leg)
  const main = p.parts[p.main].node;
  let b0 = deep * y0, b1 = deep * y1, b2 = deep * y2;
  if (main >= 0) {
    const e = strips.E[main], x = strips.X[main], n = strips.long[main], l0 = (e[0] - x[0]) / n, l1 = (e[1] - x[1]) / n, l2 = (e[2] - x[2]) / n;
    const back = Math.min(0, y0 * l0 + y1 * l1 + y2 * l2), left = 1 - back * back, turn = back < 0 ? clamp((left - 0.04) / 0.2, 0, 1) : 0;
    if (turn) {
      b0 = deep * (y0 * (1 - turn) + (y0 - l0 * back) / left * turn);
      b1 = deep * (y1 * (1 - turn) + (y1 - l1 * back) / left * turn);
      b2 = deep * (y2 * (1 - turn) + (y2 - l2 * back) / left * turn);
    }
  }
  // (the front of a shin that is bent back under its thigh faces down: it does not press the cloth below the knee that has to lie on it)
  if (knee && p.sides[i - 1].share > 0) {
    const u = apply3(now[i - 1].turn, p.sides[i - 1].side), down = Math.min(0, b0 * u[0] + b1 * u[1] + b2 * u[2]) * Math.min(1, p.sides[i - 1].share * 2);
    b0 -= u[0] * down; b1 -= u[1] * down; b2 -= u[2] * down;
  }
  strips.move(p.parts, b0, b1, b2, push, leg, room);
  v[0] += b0; v[1] += b1; v[2] += b2;
}

/** How the strips' joints are turned for a pose of the body, given by the turns and places of its joints, and how far each is moved from where it is sewn
 *  on; hung: as each would hang by itself. All three by joint */
function layCloth(cloth, turned, placed, heading) {
  const { nodes, points, links, legs } = cloth, strips = new Strips(cloth), way = new Way(cloth, turned, placed, heading), one = [0, 0, 0], two = [0, 0, 0];
  for (let step = 0; step <= STEPS; step++) {
    const t = step / STEPS, last = step === STEPS, now = way.at(t, strips.R, strips.P);
    strips.steep = Math.min(0.9, Math.max(0, ...now.map(leg => leg.dir[1])));
    strips.hangOn(way.yaw, step === 0);
    for (let round = 0; round < (last ? ROUNDS + LAST : ROUNDS); round++) {
      const down = last && round >= ROUNDS ? 1 - (round - ROUNDS + 1) / LAST : 1;      // (it comes to lie on them)
      if (down > 0) strips.fall(down); else strips.place();
      if (round < ROUNDS) for (const link of links) {
        strips.spot(link.a.parts, one);
        strips.spot(link.b.parts, two);
        const x = two[0] - one[0], y = two[1] - one[1], z = two[2] - one[2], far = length(x, y, z), sum = strips.hold(link.a) + strips.hold(link.b);
        if (far <= link.most || sum < 0.02) continue;
        const by = (far - link.most) / far, all = PULL / (sum + SLACK);
        strips.move(link.a.parts, x * by, y * by, z * by, all);
        strips.move(link.b.parts, -x * by, -y * by, -z * by, all);
      }
      for (const p of points) {
        const v = strips.spot(p.parts, one), held = strips.hold(p);
        if (held < 0.02) continue;
        const push = Math.min(1, held / 0.06) / (held + SLACK);         // (a point close to where its strip begins would turn all of it far round)
        if (v[1] < p.low) { strips.move(p.parts, 0, p.low - v[1], 0, push); v[1] = p.low; }
        for (let i = 0; i < legs.length; i++) offLeg(strips, way, legs, now, p, i, v, push, t);
      }
    }
    strips.place();
  }
  const out = { turned: [], moved: [], hung: [] };
  nodes.forEach((q, k) => { out.turned[q.joint] = strips.R[q.joint]; out.moved[q.joint] = strips.D[k]; out.hung[q.joint] = strips.B[k]; });
  return out;
}

module.exports = { layCloth };
