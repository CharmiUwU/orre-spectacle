// Sums with places and ways, [x, y, z], and with turns, nine numbers row by row.
const clamp = (v, low, high) => Math.max(low, Math.min(high, v));
const plus = (a, b) => [a[0] + b[0], a[1] + b[1], a[2] + b[2]];
const minus = (a, b) => [a[0] - b[0], a[1] - b[1], a[2] - b[2]];
const turned = (r, v) => [0, 1, 2].map(k => r[k * 3] * v[0] + r[k * 3 + 1] * v[1] + r[k * 3 + 2] * v[2]);
const times = (a, b) => [0, 1, 2].flatMap(r => [0, 1, 2].map(c => a[r * 3] * b[c] + a[r * 3 + 1] * b[3 + c] + a[r * 3 + 2] * b[6 + c]));
const back = r => [r[0], r[3], r[6], r[1], r[4], r[7], r[2], r[5], r[8]];

// the turn about the axis [x, y, z] by as many radians as the axis is long
function turn([x, y, z]) {
  const angle = Math.sqrt(x * x + y * y + z * z);
  if (angle < 1e-9) return [1, 0, 0, 0, 1, 0, 0, 0, 1];
  x /= angle; y /= angle; z /= angle;
  const c = Math.cos(angle), s = Math.sin(angle), k = 1 - c;
  return [c + x * x * k, x * y * k - z * s, x * z * k + y * s,
    x * y * k + z * s, c + y * y * k, y * z * k - x * s,
    x * z * k - y * s, y * z * k + x * s, c + z * z * k];
}

module.exports = { clamp, plus, minus, turned, times, back, turn };
