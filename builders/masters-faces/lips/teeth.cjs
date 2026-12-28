// The teeth: a clean band of the upper row under the lip in a shout and in a laugh and next to nothing of the lower one, neither of them in a small round
// mouth, and no row before the lips or through the skin in any mix of the shapes.
const { FEW } = require('./corners.cjs');
const { SHAPES, mix, posed } = require('./shapes.cjs');
const { clamp } = require('./vectors.cjs');
const { FRONT, VIEWS, cover, outside, seen } = require('./views.cjs');

const SHOUT = 'open raised:0.6', LAUGH = 'open:0.8 smile', CALL = 'open:0.75 narrow';
const CLOSE = 0.008;                                    // so far teeth may stand before the edge of the lips
// mixes in which the teeth are looked at, one after the other; in the shape named last they give way where they stand out
const MIXES = ['open', 'open:0.5', 'raised', 'open raised', 'open:0.5 raised', 'wide', 'open wide', 'wide raised', 'narrow', 'open:0.5 narrow', 'open narrow',
  'open raised:0.6 narrow', 'smile', 'open:0.5 smile', 'open smile', 'open raised smile', 'raised smile', 'wide smile', 'frown', 'open:0.5 frown', 'open frown',
  'open raised frown', 'pressed', 'open:0.3 pressed', 'open pressed', 'wide pressed', 'frown pressed', 'smile pressed', 'narrow pressed', 'raised pressed',
  'narrow frown', 'smile:0.5 wide', 'frown wide', 'raised frown', 'open smile wide'];
const STEPS = [0.03, 0.06, 0.1, 0.15, 0.2, 0.26];       // how far they give way, in the mouth's size

// the upper row's band in a shout and in a laugh, and none of it in a small round mouth
function showUpper(lips) {
  const { near, table, size } = lips, x = 0.22 * near.wide;
  const [upper, lower] = ['Upper', 'Lower'].map(side => {
    const joints = [`${side}Lip`, `L${side}LipA`, `R${side}LipA`].map(name => lips.number(name)), on = i => joints.includes(table.own[near.joint[i]]);
    return [...new Set(near.skin)].filter(i => [0, 1, 2, 3].reduce((sum, c) => sum + (on(i * 4 + c) ? near.weight[i * 4 + c] : 0), 0) > 0.7);
  });
  // how high the edge of these points is, the middle one of five places across the mouth; way 1: their upper edge, -1: the lower one
  const edge = (at, points, way) => {
    const heights = [-0.7, -0.35, 0, 0.35, 0.7].map(across => points.filter(i => Math.abs(at[i * 3] - near.middle[0] - across * x) < 0.4 * x))
      .filter(there => there.length).map(there => there.map(i => at[i * 3 + 1]).reduce((a, b) => (way * b > way * a ? b : a)));
    return heights.sort((a, b) => a - b)[heights.length >> 1];
  };
  // -> how high the mouth is open, and how much of that is teeth
  const band = text => {
    const at = posed(near, table, mix(text)), lip = edge(at, upper, -1), teeth = edge(at, near.upper, -1);
    return [lip - edge(at, lower, 1), teeth === undefined ? 0 : lip - teeth];
  };
  const [open, smile, narrow] = ['open', 'smile', 'narrow'].map(shape => lips.move(shape, 'UpperTeeth'));
  let [high, teeth] = band(SHOUT);
  open[1] += clamp(teeth - 0.3 * high, 0, 0.12 * size) - clamp(0.18 * high - teeth, 0, 0.25 * size);
  [high, teeth] = band(LAUGH);
  smile[1] += clamp(teeth - 0.35 * high, 0, 0.1 * size) - clamp(0.22 * high - teeth, 0, 0.2 * size);
  [high, teeth] = band(CALL);
  narrow[1] += clamp(teeth - 0.05 * high, 0, 0.16 * size);
  narrow[2] -= 0.04 * size;
}

// the lower row goes down and back until it is out of sight in a shape, but not through the chin
function hideLower({ near, table, size }, way, row, mixes, hidden) {
  const worst = () => Math.max(...mixes.map(text => {
    const sides = cover(near, table, mix(text));
    return outside(near, sides, sides.at, row, CLOSE);
  }));
  let least = Infinity;
  for (let k = 0; k < 10 && !hidden(); k++) {
    if (!k) least = worst();
    const [, y, z] = way;
    way[1] -= 0.02 * size; way[2] -= 0.012 * size;
    const now = worst();
    if (now > Math.max(FEW, least)) { way[1] = y; way[2] = z; break; }
    least = Math.min(least, now);
  }
}

function placeTeeth(lips) {
  const { near, table, size } = lips, upper = near.upper.length && lips.has('UpperTeeth'), lower = near.lower.length && lips.has('LowerTeeth');
  if (!upper && !lower) return;
  const upperRow = near.upper.concat(near.upperGum), lowerRow = near.lower.concat(near.lowerGum);
  if (upper) showUpper(lips);
  if (lower) {
    const looks = (text, views) => views.map(view => seen(near, table, text, view, near.lower));
    hideLower(lips, lips.move('open', 'LowerTeeth'), lowerRow, ['open', 'open raised'], () => {
      const [a, b, c] = looks(SHOUT, VIEWS.slice(0, 3));
      return a.teeth <= 0.01 * a.open && b.teeth + c.teeth <= 0.06 * (b.open + c.open);
    });
    hideLower(lips, lips.move('narrow', 'LowerTeeth'), lowerRow, [CALL, 'open narrow'], () => {
      const [a, b] = looks(CALL, VIEWS.slice(0, 2));
      return a.teeth <= 0.01 * a.open && b.teeth <= 0.03 * b.open;
    });
  }
  for (const name of ['UpperTeeth', 'LowerTeeth']) if (lips.has(name)) lips.move('pressed', name)[2] -= 0.03 * size;

  // Where a row stands out it gives way. The upper one may not take the band of teeth out of the shout or the laugh, wide or not: a few places of the picture
  // in the rarest mix are the lesser evil. Nor may the lower one bare what is under it.
  const full = [SHOUT, LAUGH, 'open wide', 'open:0.8 smile wide'];
  const band = text => { const { teeth, open } = seen(near, table, text, FRONT, upperRow); return teeth / Math.max(1, open); };
  const bands = upper ? full.map(band) : [];
  const thin = shape => ['open', 'wide', 'smile', 'raised'].includes(shape)
    && full.some((text, k) => mix(text)[SHAPES.indexOf(shape)] && band(text) < 0.5 * bands[k]);
  const bared = text => { const { teeth, open, loose } = seen(near, table, text, FRONT, near.lower); return teeth > 0.2 * open || loose > 0.1; };
  for (let round = 0; round < 2; round++) for (const text of MIXES) {
    const strengths = mix(text), sides = cover(near, table, strengths), shape = text.split(' ').pop().split(':')[0];
    const strength = strengths[SHAPES.indexOf(shape)];
    for (const [name, row, up] of [['UpperTeeth', upperRow, 1], ['LowerTeeth', lowerRow, -1]]) {
      if (!row.length || !lips.has(name)) continue;
      const first = outside(near, sides, sides.at, row, CLOSE), way = lips.move(shape, name), from = way.slice();
      if (first <= FEW) continue;
      const before = up < 0 && bared(text), spoils = () => (up > 0 ? thin(shape) : !before && bared(text));
      let least = first, best = null;
      search: for (const step of STEPS) for (const [y, z] of [[0, -1], [-0.7 * up, -0.7], [0.7 * up, -0.7], [up, 0], [-up, 0]]) {
        way[1] = from[1] + y * step * size / strength;
        way[2] = from[2] + z * step * size / strength;
        const count = outside(near, sides, posed(near, table, strengths), row, CLOSE);
        if (count >= 0.8 * least || spoils()) continue;
        least = count;
        best = way.slice();
        if (count <= FEW) break search;
      }
      if (least > 0.6 * first && first < 60) best = null;
      (best || from).forEach((v, c) => { way[c] = v; });
    }
  }
}

module.exports = { placeTeeth };
