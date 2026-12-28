// The skin of the face around a mouth.
const { EMPTY, FRONT, blank, paint } = require('./views.cjs');

// How far forward it is at a place of the face, near to where it is expected. It is the mean of a little above and a little below, so that the groove between
// the lips does not count.
function forward({ at, skin }, x, y, z, gap) {
  const hit = height => {
    let best = null;
    for (let i = 0; i < skin.length; i += 3) {
      const [p, q, r] = [skin[i] * 3, skin[i + 1] * 3, skin[i + 2] * 3];
      if (Math.min(at[p], at[q], at[r]) > x || Math.max(at[p], at[q], at[r]) < x) continue;
      if (Math.min(at[p + 1], at[q + 1], at[r + 1]) > height || Math.max(at[p + 1], at[q + 1], at[r + 1]) < height) continue;
      const area = (at[q] - at[p]) * (at[r + 1] - at[p + 1]) - (at[r] - at[p]) * (at[q + 1] - at[p + 1]);
      if (Math.abs(area) < 1e-12) continue;
      const f = ((at[q] - x) * (at[r + 1] - height) - (at[r] - x) * (at[q + 1] - height)) / area;
      const g = ((at[r] - x) * (at[p + 1] - height) - (at[p] - x) * (at[r + 1] - height)) / area, e = 1 - f - g;
      if (f < -1e-6 || g < -1e-6 || e < -1e-6) continue;
      const depth = f * at[p + 2] + g * at[q + 2] + e * at[r + 2];
      if (Math.abs(depth - z) < 0.45 && (best === null || depth > best)) best = depth;
    }
    return best;
  };
  const found = [hit(y - gap), hit(y + gap)].filter(v => v !== null);
  return found.length ? found.reduce((sum, v) => sum + v, 0) / found.length : null;
}

// half the width of the face at the height of the mouth, as it is seen from the front
function breadth(near) {
  const size = 192, half = near.half + 0.4, centre = size / 2, one = half / centre;
  const picture = paint(blank(size), near.at, near.skin, FRONT, near.middle, half, size);
  return Math.min(...[0, 0.05, 0.1].map(up => {
    const row = Math.floor(centre - up / one) * size;
    let right = centre, left = centre - 1;
    while (right < size && picture[row + right] > EMPTY) right++;
    while (left >= 0 && picture[row + left] > EMPTY) left--;
    return Math.min((right - centre) * one, (centre - left - 1) * one);
  }));
}

module.exports = { forward, breadth };
