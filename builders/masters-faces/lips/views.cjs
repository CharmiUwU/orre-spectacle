// Small pictures of a mouth from nine sides: for each place in one of them how near the nearest surface is. They tell what is seen in the opening and what
// comes through the skin.
const { mix, posed } = require('./shapes.cjs');

const SIZE = 144, EMPTY = -1e9;
// how far to the side and how far up one looks from, in degrees; the first is from the front
const ANGLES = [[0, 0], [30, 0], [-30, 0], [60, 0], [-60, 0], [0, 35], [0, -35], [40, -30], [-40, -30]];
const VIEWS = ANGLES.map(([side, up]) => {
  const c = Math.cos(side * Math.PI / 180), s = Math.sin(side * Math.PI / 180), e = Math.cos(up * Math.PI / 180), f = Math.sin(up * Math.PI / 180);
  return [c, 0, -s, -f * s, e, -f * c, e * s, f, e * c];
});
const FRONT = VIEWS[0], BEFORE = VIEWS.slice(0, 3);

const blank = (size = SIZE) => new Float64Array(size * size).fill(EMPTY);

// draws triangles into a picture that shows as much as `half` to each side of the place `middle`
function paint(picture, at, triangles, view, middle, half, size = SIZE) {
  const scale = size / 2 / half, centre = size / 2, X = [0, 0, 0], Y = [0, 0, 0], Z = [0, 0, 0];
  for (let t = 0; t < triangles.length; t += 3) {
    for (let c = 0; c < 3; c++) {
      const i = triangles[t + c] * 3, x = at[i] - middle[0], y = at[i + 1] - middle[1], z = at[i + 2] - middle[2];
      X[c] = centre + scale * (view[0] * x + view[1] * y + view[2] * z);
      Y[c] = centre - scale * (view[3] * x + view[4] * y + view[5] * z);
      Z[c] = view[6] * x + view[7] * y + view[8] * z;
    }
    const area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0]);
    if (Math.abs(area) < 1e-9) continue;
    const left = Math.max(0, Math.floor(Math.min(X[0], X[1], X[2]))), right = Math.min(size - 1, Math.ceil(Math.max(X[0], X[1], X[2])));
    const top = Math.max(0, Math.floor(Math.min(Y[0], Y[1], Y[2]))), bottom = Math.min(size - 1, Math.ceil(Math.max(Y[0], Y[1], Y[2])));
    for (let y = top; y <= bottom; y++) for (let x = left; x <= right; x++) {
      const f = ((X[1] - x - 0.5) * (Y[2] - y - 0.5) - (X[2] - x - 0.5) * (Y[1] - y - 0.5)) / area;
      const g = ((X[2] - x - 0.5) * (Y[0] - y - 0.5) - (X[0] - x - 0.5) * (Y[2] - y - 0.5)) / area, e = 1 - f - g;
      if (f < -1e-7 || g < -1e-7 || e < -1e-7) continue;
      const depth = f * Z[0] + g * Z[1] + e * Z[2], i = y * size + x;
      if (depth > picture[i]) picture[i] = depth;
    }
  }
  return picture;
}

// several lots of triangles in one picture
const layers = (near, at, view, lots, picture = blank()) => lots.reduce((map, lot) => paint(map, at, lot, view, near.middle, near.half), picture);

// a picture grown by one place on all sides
function wider(picture, size = SIZE) {
  const out = picture.slice();
  for (let y = 1; y < size - 1; y++) for (let x = 1; x < size - 1; x++) {
    const i = y * size + x;
    out[i] = Math.max(picture[i], picture[i - 1], picture[i + 1], picture[i - size], picture[i + size]);
  }
  return out;
}

// the skin with hair and beard, and the opening, from all sides
function cover(near, table, strengths) {
  const at = posed(near, table, strengths);
  return { at, sides: VIEWS.map(view => {
    const gate = layers(near, at, view, [near.gate]);
    return { skin: layers(near, at, view, [near.skin, near.other]), gate, around: wider(gate) };
  }) };
}

// how much of these triangles is seen outside the opening, or further than `room` before the edge of the lips
function outside(near, { sides }, at, triangles, room) {
  let sum = 0;
  VIEWS.forEach((view, k) => {
    const picture = layers(near, at, view, [triangles]), { skin, gate, around } = sides[k];
    let count = 0;
    for (let i = 0; i < picture.length; i++) {
      if (picture[i] > skin[i] + 0.002 && (around[i] === EMPTY || (gate[i] > EMPTY && picture[i] > gate[i] + room))) count++;
    }
    sum += Math.max(0, count - 1);
  });
  return sum;
}

// What is seen from one side in a mix, in places of the picture: of a row of teeth, of all that is behind the lips, of the opening. And loose: in which share
// of the opening's columns the hollow or the tongue is seen between a lower tooth and the lip under it.
function seen(near, table, text, view, row) {
  const at = posed(near, table, mix(text)), skin = layers(near, at, view, [near.skin, near.other]);
  const all = layers(near, at, view, [near.hollow, near.upper, near.lower], skin.slice());
  const own = layers(near, at, view, [row]), hole = layers(near, at, view, [near.gate]);
  let teeth = 0, mouth = 0, open = 0, loose = 0, across = 0;
  for (let x = 0; x < SIZE; x++) {
    let low = -1, end = -1, any = 0;
    for (let y = 0; y < SIZE; y++) {
      const i = y * SIZE + x, tooth = own[i] > EMPTY && own[i] >= all[i], behind = all[i] > skin[i];
      if (tooth) teeth++;
      if (behind) mouth++;
      if (hole[i] === EMPTY) continue;
      open++;
      any = 1;
      if (behind) end = y;
      if (behind && tooth) low = y;
    }
    across += any;
    if (low >= 0 && end - low > 2) loose++;
  }
  return { teeth, mouth, open, loose: across ? loose / across : 0 };
}

// how much of clothes, hair or beard is seen inside the open mouth, before the hollow: a chin may bend into a coat
function clothes(near, table, strengths) {
  const at = posed(near, table, strengths);
  return Math.max(...BEFORE.map(view => {
    const hollow = layers(near, at, view, [near.hollow, near.upper, near.lower, near.skin]);
    const other = layers(near, at, view, [near.other]), hole = layers(near, at, view, [near.gate]);
    let count = 0;
    for (let i = 0; i < hole.length; i++) if (hole[i] > EMPTY && other[i] > hollow[i] && other[i] < hole[i] - 0.05) count++;
    return count;
  }));
}

module.exports = { EMPTY, VIEWS, FRONT, BEFORE, blank, paint, wider, cover, outside, seen, clothes };
