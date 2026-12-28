// How the lips go in each shape. The numbers are round ones after the trainers of Sword, whose mouths have the same joints, in shares of the mouth's own size.
// Where the middle of a lip and the corners go is given; the joints between them get what brings the lips' edge nearest to an even curve through the three,
// because they lie at a fifth of the width in one model and at a third in another, and the edge follows them more or less.
const { CORE, MORE, BROWS, WALLS, ON_JAW } = require('./names.cjs');
const { around } = require('./near.cjs');
const { SHAPES } = require('./shapes.cjs');
const { forward } = require('./skin.cjs');
const { clamp, plus } = require('./vectors.cjs');

// shape -> joint -> [away from the middle in widths of the mouth, up in its size, out of the face in its size]. Left and right are one entry; A is the place
// half-way between the middle and the corner.
const WAYS = {
  open: { SideLip: [-0.03, -0.05, 0], UpperLipA: [0.03, 0.045, 0], UpperLip: [0, 0.06, 0], LowerLipA: [0.05, 0.02, 0] },
  wide: { SideLip: [0.13, 0.01, 0], UpperLipA: [0.09, 0, 0], LowerLipA: [0.09, 0, 0] },
  narrow: {
    SideLip: [-0.27, -0.07, 0], UpperLipA: [-0.13, -0.01, 0.03], UpperLip: [0, 0, 0.05], LowerLipA: [-0.13, -0.01, 0.03], LowerLip: [0, 0, 0.05],
  },
  smile: { SideLip: [0.1, 0.19, 0], UpperLipA: [0.1, 0.05, 0], LowerLipA: [0.1, 0.05, 0] },
  frown: { SideLip: [-0.03, -0.14, 0], UpperLipA: [0, -0.02, 0], UpperLip: [0, 0.02, 0], LowerLipA: [0, -0.02, 0], LowerLip: [0, 0.02, 0] },
  raised: { SideLip: [0, 0.03, 0], UpperLipA: [0.02, 0.1, 0], UpperLip: [0, 0.12, 0] },
  pressed: {
    SideLip: [-0.04, 0, 0], UpperLipA: [0, -0.025, -0.01], UpperLip: [0, -0.03, -0.01], LowerLipA: [0, 0.035, -0.01], LowerLip: [0, 0.045, -0.01],
  },
};
const SHUT = ['wide', 'narrow', 'smile', 'frown'];      // here the lips stay on each other
const LIPS = ['UpperLip', 'LowerLip'], SIDES = [['L', 1], ['R', -1]], NONE = [0, 0, 0];
const ORDINARY = 0.52;                                  // the width of an ordinary mouth
const BETWEEN = 0.52;                                   // how far A is from the middle to the corner

// an even curve through its values at the middle, at A and at the corner
function curve(a, b, c, far) {
  const k = ((b - a) - (c - a) * BETWEEN) / (BETWEEN * BETWEEN - BETWEEN);
  return a + (c - a - k) * far + k * far * far;
}

// Least squares for the one or two joints between the middle and the corner, so that each point goes as it is wanted to. `like` is what they do where no point
// says otherwise.
function fit(points, middle, corner, like, wanted) {
  let a = 0.05, b = 0, c = 0.05;
  const u = like[0].map(v => v * a), v = like[1].map(q => q * c);
  for (const point of points) {
    const [x, y, m, o] = point.shares;
    if (x + y < 0.15) continue;
    const want = wanted(point);
    a += x * x; b += x * y; c += y * y;
    for (let k = 0; k < 3; k++) {
      const left = want[k] - m * middle[k] - o * corner[k];
      u[k] += x * left; v[k] += y * left;
    }
  }
  const det = a * c - b * b;
  return [u.map((q, k) => (c * q - b * v[k]) / det), v.map((q, k) => (a * q - b * u[k]) / det)];
}

class Lips {
  constructor(head) {
    const has = Object.keys(head.no), jaw = CORE.filter(name => name in head.no).indexOf('LowerJaw');
    this.head = head;
    this.near = around(head);
    this.names = [...CORE.filter(name => name in head.no), ...has.filter(name => MORE.test(name) || WALLS.test(name)), ...has.filter(name => BROWS.test(name))];
    const list = this.names.map(name => head.no[name]);
    const moved = j => { while (j >= 0 && !list.includes(j)) j = head.parents[j]; return list.indexOf(j); };
    this.table = {
      list,                                             // the moved joints
      up: this.names.map(name => (ON_JAW.test(name) ? jaw : -1)),       // the one above it in this list
      rest: this.names.map(name => this.place(name)),
      move: SHAPES.map(() => list.map(() => [0, 0, 0, 0, 0, 0])),
      own: head.parents.map((_, j) => moved(j)),        // for every joint of the model the moved one it goes along with
    };
    this.wide = this.near.wide;
    this.size = Math.sqrt(this.wide * ORDINARY);        // a small mouth moves more than its width says and a large one less
    this.edges = Object.fromEntries(LIPS.flatMap(part => SIDES.map(([side]) => [side + part, this.edge(side, part)])));
  }

  has(name) { return name in this.head.no; }

  place(name) { return this.head.places[this.head.no[name]]; }

  number(name) { return this.names.indexOf(name); }

  move(shape, name) { return this.has(name) ? this.table.move[SHAPES.indexOf(shape)][this.number(name)] : NONE; }

  set(shape, name, way) { if (this.has(name)) way.forEach((v, c) => { this.move(shape, name)[c] = v; }); }

  // how far a place is from the middle (0) to the corner (1)
  far(x) { return Math.min(1, Math.abs(x) / (this.wide / 2)); }

  // how far out of the face the lips' own line is at x
  line(x, part) {
    const between = [`L${part}A`, 'LSideLip'].filter(name => this.has(name)).map(name => this.place(name)), knots = [[0, this.place(part)[2]]];
    for (const at of between) knots.push([Math.abs(at[0]), at[2]]);
    x = Math.abs(x);
    for (let i = 1; i < knots.length; i++) {
      const [from, a] = knots[i - 1], [to, b] = knots[i];
      if (x <= to) return a + (b - a) * (x - from) / (to - from);
    }
    return knots[knots.length - 1][1];
  }

  // what a way along the face needs out of it: inward on the lips' own line, outward and up or down on the skin beside it
  along(at, dx, dy, part) {
    const x = at[0] + dx, skin = (across, up) => forward(this.near, across, up, at[2], 0.1 * this.size);
    const step = (from, to, by, least, most) => (from === null || to === null ? 0 : clamp(to - from, -least * Math.abs(by), most * Math.abs(by)));
    let out = 0;
    if (Math.abs(x) < Math.abs(at[0]) - 1e-6) out += this.line(x, part) - this.line(at[0], part);
    else if (dx) out += step(skin(at[0], at[1]), skin(x, at[1]), dx, 1.2, 0.6);
    if (dy) out += step(skin(x, at[1]), skin(x, at[1] + dy), dy, 0.4, 0.3);
    return out;
  }

  // the joints a side of a lip hangs on: A, B, the middle, the corner
  four(side, part) { return [`${side}${part}A`, `${side}${part}B`, part, `${side}SideLip`].map(name => (this.has(name) ? this.number(name) : -2)); }

  // the points of a side of a lip's edge, each with its shares of those four
  edge(side, part) {
    const { near, table } = this, own = this.four(side, part), way = side === 'L' ? 1 : -1, known = new Set(), points = [];
    if (own[0] < 0) return points;
    for (const i of near.rows ? near.rows[LIPS.indexOf(part)] : new Set(near.skin)) {
      const at = [0, 1, 2].map(c => near.at[i * 3 + c]), shares = [0, 0, 0, 0];
      if (at[0] * way < 0) continue;
      let sum = 0;
      for (let c = 0; c < 4; c++) {
        const k = own.indexOf(table.own[near.joint[i * 4 + c]]);
        if (k >= 0) { shares[k] += near.weight[i * 4 + c]; sum += near.weight[i * 4 + c]; }
      }
      const key = at.map(v => Math.round(v * 500)).join() + shares.map(v => Math.round(v * 20)).join();
      if (sum <= (near.rows ? 0.4 : 0.65) || known.has(key)) continue;
      known.add(key);
      points.push({ at, shares, part, far: this.far(at[0] - near.middle[0]) });
    }
    return points;
  }

  // sets the joints of the lips in a shape by ways like those above
  lay(shape, ways) {
    const { wide, size } = this, of = name => ways[name] || NONE, corner = of('SideLip');
    for (const [side, k] of SIDES) {
      const name = `${side}SideLip`, dx = k * wide * corner[0], dy = size * corner[1];
      this.set(shape, name, [dx, dy, size * corner[2] + this.along(this.place(name), dx, dy, 'UpperLip')]);
    }
    for (const part of LIPS) {
      const [, up, out] = of(part);
      this.set(shape, part, [0, size * up, size * out + this.along(this.place(part), 0, size * up, part)]);
    }
    const shut = SHUT.includes(shape);
    if (shut) {
      const [a, b] = LIPS.map(part => this.move(shape, part));
      a[2] = b[2] = (a[2] + b[2]) / 2;
    }
    const way = (part, k, at, far) => {
      const middle = of(part), a = of(part + 'A'), dx = k * wide * curve(0, a[0], corner[0], far), dy = size * curve(middle[1], a[1], corner[1], far);
      return [dx, dy, size * curve(middle[2], a[2], corner[2], far) + this.along(at, dx, dy, part)];
    };
    for (const [side, k] of SIDES) for (const lips of shut ? [LIPS] : LIPS.map(part => [part])) {
      const parts = lips.filter(part => this.has(`${side}${part}A`));
      if (!parts.length) continue;
      const like = ['A', 'B'].map(e => parts.map(part => {
        const name = side + part + e;
        return this.has(name) ? way(part, k, this.place(name), this.far(this.place(name)[0])) : NONE;
      }).reduce(plus).map(v => v / parts.length));
      const points = parts.flatMap(part => this.edges[side + part]), wanted = point => way(point.part, k, point.at, point.far);
      const found = fit(points, this.move(shape, parts[0]), this.move(shape, `${side}SideLip`), like, wanted);
      for (const part of parts) found.forEach(([x, y, z], e) => this.set(shape, side + part + 'AB'[e],
        [clamp(x, -0.45 * wide, 0.45 * wide), clamp(y, -0.3 * size, 0.3 * size), clamp(z, -0.4 * size, 0.4 * size)]));
    }
  }

  // a shape as it stands above, with this part of the ways to the side
  give(shape, part = 1) { this.lay(shape, Object.fromEntries(Object.entries(WAYS[shape]).map(([name, [x, y, z]]) => [name, [x * part, y, z]]))); }
}

module.exports = { WAYS, SIDES, LIPS, NONE, Lips, curve, fit };
