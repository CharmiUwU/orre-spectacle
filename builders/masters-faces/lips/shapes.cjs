// The eight shapes of a mouth. A table says for each moved joint how it goes ([x, y, z]) and turns (about [x, y, z], in radians) in a shape at full strength;
// the game mixes the shapes, each with a strength of its own.
const { minus, plus, times, turn, turned } = require('./vectors.cjs');

const SHAPES = ['open', 'wide', 'narrow', 'smile', 'frown', 'raised', 'pressed', 'brows'];
const REST = SHAPES.map(() => 0);

// 'open:0.5 smile' -> the strength of each shape
function mix(text) {
  const named = new Map(text.split(' ').map(word => word.split(':')));
  return SHAPES.map(shape => (named.has(shape) ? +(named.get(shape) || 1) : 0));
}

// where each moved joint is: [its turn, its place]. Its way and its turn begin where it is at rest, and it goes along with the joint above it
function frames({ rest, up, move }, strengths) {
  const out = [];
  rest.forEach((place, i) => {
    const sum = new Array(6).fill(0);
    strengths.forEach((strength, s) => { if (strength) for (let c = 0; c < 6; c++) sum[c] += strength * move[s][i][c]; });
    const own = turn(sum.slice(3)), way = sum.slice(0, 3);
    if (up[i] < 0) { out.push([own, plus(place, way)]); return; }
    const [above, at] = out[up[i]];
    out.push([times(above, own), plus(turned(above, plus(minus(place, rest[up[i]]), way)), at)]);
  });
  return out;
}

// the points near the mouth in a mix
function posed({ at, joint, weight }, table, strengths) {
  const moved = frames(table, strengths).map(([r, place], i) => [...r, ...minus(place, turned(r, table.rest[i]))]), out = new Float64Array(at.length);
  for (let i = 0; i < at.length / 3; i++) {
    const x = at[i * 3], y = at[i * 3 + 1], z = at[i * 3 + 2];
    let a = 0, b = 0, c = 0, sum = 0;
    for (let k = 0; k < 4; k++) {
      const share = weight[i * 4 + k];
      if (!share) continue;
      sum += share;
      const own = table.own[joint[i * 4 + k]];
      if (own < 0) { a += share * x; b += share * y; c += share * z; continue; }
      const m = moved[own];
      a += share * (m[0] * x + m[1] * y + m[2] * z + m[9]);
      b += share * (m[3] * x + m[4] * y + m[5] * z + m[10]);
      c += share * (m[6] * x + m[7] * y + m[8] * z + m[11]);
    }
    out[i * 3] = a / sum; out[i * 3 + 1] = b / sum; out[i * 3 + 2] = c / sum;
  }
  return out;
}

module.exports = { SHAPES, REST, mix, frames, posed };
