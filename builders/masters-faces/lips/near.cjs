// What is near a mouth: its points with their joints, and the triangles of the skin, of the hollow behind the lips, of either row of teeth, of the opening
// between the lips, and of what else there is (hair, a beard, a collar).
const { CORE, RING } = require('./names.cjs');

const INSIDE = /mouth|teeth|tooth|tongue/, FACE = /face|skin/;

// how much of a point hangs on these joints
function share({ joint, weight }, joints, i) {
  let sum = 0;
  for (let k = 0; k < 4; k++) if (joints.has(joint[i * 4 + k])) sum += weight[i * 4 + k];
  return sum;
}

// For each triangle how much of the whole piece it belongs to hangs on the mouth's joints. In three files the mouth has no material of its own: there the
// hollow and the teeth are the pieces that mostly do. And one has a pair of glasses in the mouth's material.
function pieces(part, triangles, load) {
  const root = new Map(), sums = new Map(), done = new Set(), key = i => [0, 1, 2].map(c => Math.round(part.at[i * 3 + c] * 500)).join();
  const find = k => {
    while (root.get(k) !== k) { root.set(k, root.get(root.get(k))); k = root.get(k); }
    return k;
  };
  for (const corners of triangles) {
    const [a, b, c] = corners.map(key);
    for (const k of [a, b, c]) if (!root.has(k)) root.set(k, k);
    root.set(find(b), find(a));
    root.set(find(c), find(a));
  }
  for (const i of triangles.flat()) {
    if (done.has(key(i))) continue;
    done.add(key(i));
    const top = find(key(i)), sum = sums.get(top) || [0, 0];
    sum[0] += load(i);
    sum[1]++;
    sums.set(top, sum);
  }
  return corners => {
    const [sum, count] = sums.get(find(key(corners[0])));
    return sum / count;
  };
}

// The mouth is a hole in the skin, so the lips' edge is where triangles have no neighbour. -> the points of the upper and of the lower lip's edge, or nothing
// where there is no such hole
function rows(head, near) {
  const [upper, lower, corner] = [/^[LR]?UpperLip[AB]?$/, /^[LR]?LowerLip[AB]?$/, /^[LR]SideLip$/].map(test => {
    const joints = new Set(Object.keys(head.no).filter(name => test.test(name)).map(name => head.no[name]));
    return i => share(near, joints, i);
  });
  const same = new Map(), edges = new Map(), found = [[], []];
  const one = i => {
    const key = [0, 1, 2].map(c => Math.round(near.at[i * 3 + c] * 5000)).join() + (upper(i) - lower(i)).toFixed(1);
    if (!same.has(key)) same.set(key, i);
    return same.get(key);
  };
  for (let i = 0; i < near.skin.length; i += 3) {
    const v = [near.skin[i], near.skin[i + 1], near.skin[i + 2]].map(one);
    if (v[0] === v[1] || v[1] === v[2] || v[0] === v[2]) continue;
    for (let c = 0; c < 3; c++) {
      const p = v[c], q = v[(c + 1) % 3], key = `${Math.min(p, q)},${Math.max(p, q)}`;
      edges.set(key, (edges.get(key) || 0) + 1);
    }
  }
  for (const i of new Set([...edges].filter(([, count]) => count === 1).flatMap(([key]) => key.split(',').map(Number)))) {
    const a = upper(i), b = lower(i), c = corner(i);
    if (a + b + c < 0.45 || Math.abs(near.at[i * 3 + 1] - near.middle[1]) > 0.3) continue;
    if (c > 0.75 || a >= b) found[0].push(i);
    if (c > 0.75 || b > a) found[1].push(i);
  }
  const x = i => near.at[i * 3], whole = row => row.length > 3 && Math.max(...row.map(x)) - Math.min(...row.map(x)) > 0.6 * near.wide;
  return found.every(whole) ? found : null;
}

// the opening: a strip from the upper lip's edge to the lower one's. Where no edge was found it goes through the joints of the lips, which lie on it
function gate(head, near) {
  const x = i => near.at[i * 3], strip = [];
  const joints = side => ['RSideLip', `R${side}LipA`, `${side}Lip`, `L${side}LipA`, 'LSideLip'].filter(name => name in head.no).map(name => {
    near.at.push(...head.places[head.no[name]]);
    near.joint.push(head.no[name], 0, 0, 0);
    near.weight.push(1, 0, 0, 0);
    return near.at.length / 3 - 1;
  });
  const [a, b] = (near.rows || ['Upper', 'Lower'].map(joints)).map(row => [...row].sort((i, j) => x(i) - x(j)));
  let i = 0, j = 0;
  while (i < a.length - 1 || j < b.length - 1) {
    if (j === b.length - 1 || (i < a.length - 1 && x(a[i + 1]) <= x(b[j + 1]))) { strip.push(a[i], a[i + 1], b[j]); i++; }
    else { strip.push(a[i], b[j + 1], b[j]); j++; }
  }
  return strip;
}

function around(head) {
  const place = name => head.places[head.no[name]], left = place('LSideLip'), right = place('RSideLip'), wide = left[0] - right[0];
  const middle = [(left[0] + right[0]) / 2, ...[1, 2].map(c => (place('UpperLip')[c] + place('LowerLip')[c]) / 2)];
  const half = Math.max(0.75 * wide, 0.35) + 0.4;       // how far to each side is looked at
  const lots = { skin: [], other: [], hollow: [], upper: [], lower: [], upperGum: [], lowerGum: [], lining: [] };
  const near = { at: [], joint: [], weight: [], middle, wide, half, ...lots };
  const mouth = new Set(['UpperJaw', ...CORE].filter(name => name in head.no).map(name => head.no[name])), lips = new Set(RING.map(name => head.no[name]));
  const [upper, lower] = [head.no.UpperTeeth, head.no.LowerTeeth];
  const own = head.parts.some(part => INSIDE.test(part.name)), faces = head.parts.some(part => FACE.test(part.name));
  for (const part of head.parts) {
    const { at, index, name } = part, count = at.length / 3, close = new Uint8Array(count), kept = new Int32Array(count).fill(-1), triangles = [];
    for (let i = 0; i < count; i++) {
      const [x, y, z] = at.subarray(i * 3, i * 3 + 3);
      close[i] = Math.abs(x - middle[0]) < half + 0.5 && y > middle[1] - 0.95 && y < middle[1] + 1.1 && z > place('LowerJaw')[2] - 0.3;
    }
    for (let t = 0; t < index.length; t += 3) {
      const corners = [index[t], index[t + 1], index[t + 2]];
      if (corners.some(i => close[i])) triangles.push(corners);
    }
    const piece = pieces(part, triangles, i => share(part, mouth, i));
    const hollow = corners => (own ? INSIDE.test(name) && piece(corners) > 0.02 : piece(corners) > 0.6);
    const on = joint => i => joint !== undefined && share(part, new Set([joint]), i) > 0.5;
    for (const corners of triangles) {
      for (const i of corners) if (kept[i] < 0) {
        kept[i] = near.at.length / 3;
        near.at.push(...at.subarray(i * 3, i * 3 + 3));
        near.joint.push(...part.joint.subarray(i * 4, i * 4 + 4));
        near.weight.push(...part.weight.subarray(i * 4, i * 4 + 4));
      }
      const put = lot => near[lot].push(...corners.map(i => kept[i]));
      if (!hollow(corners)) put(!faces || FACE.test(name) || corners.some(i => share(part, lips, i) > 0.3) ? 'skin' : 'other');
      else if (corners.every(on(upper))) put('upper');
      else if (corners.every(on(lower))) put('lower');
      else {
        put('hollow');
        put(corners.some(on(upper)) ? 'upperGum' : corners.some(on(lower)) ? 'lowerGum' : 'lining');
      }
    }
  }
  near.rows = rows(head, near);
  near.gate = gate(head, near);
  return Object.assign(near, { at: Float64Array.from(near.at), weight: Float64Array.from(near.weight), joint: Int32Array.from(near.joint) });
}

// the stiff rim of a mask round the mouth: a part of the clothes that hangs on the corners and yet begins some way beside them (a beard begins at the corner)
function masked(head) {
  const corners = ['LSideLip', 'RSideLip'].map(name => head.no[name]), places = corners.map(j => head.places[j]);
  let least = Infinity;
  for (const { name, at, joint, weight } of head.parts) if (/body|cloth|mask/.test(name)) for (let i = 0; i < joint.length; i++) {
    const side = corners.indexOf(joint[i]), point = (i >> 2) * 3;
    if (side >= 0 && weight[i] > 0.25) least = Math.min(least, Math.hypot(...places[side].map((v, c) => at[point + c] - v)));
  }
  return least < Infinity && least > 0.15 * (places[0][0] - places[1][0]);
}

module.exports = { around, masked };
