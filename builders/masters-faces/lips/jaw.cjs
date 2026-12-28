// The open mouth: how far the jaw turns, and the lower lip as a round line from corner to corner, as deep as the jaw takes its middle.
const { REST, frames, mix, posed } = require('./shapes.cjs');
const { back, clamp, minus, plus, turn, turned } = require('./vectors.cjs');
const { clothes, cover, outside } = require('./views.cjs');
const { WAYS, SIDES, NONE, curve, fit } = require('./ways.cjs');

const MOST = 18.5 * Math.PI / 180;                      // as far as people do
const HIGH = 0.52;                                      // how high a mouth opens, in its size
const ROUND = 0.58;                                     // the lower lip's line: 0.5 were half an ellipse
const FAULTS = 60;                                      // so many places of the small pictures may be wrong before a jaw that turns less is looked for
const OPEN = mix('open'), WIDE_OPEN = mix('open wide');

// how much of the hollow, or of these triangles, comes through the skin in a mix
function through({ near, table }, strengths, triangles = near.lining, room = 9) {
  const sides = cover(near, table, strengths);
  return outside(near, sides, sides.at, triangles, room);
}

function openJaw(lips) {
  const { near, table, wide, size } = lips, lip = lips.place('LowerLip'), joint = lips.place('LowerJaw'), long = lip[2] - joint[2];
  const jaw = lips.move('open', 'LowerJaw'), middle = strengths => frames(table, strengths)[lips.number('LowerLip')][1];
  const chin = near.skin.filter(i => {
    const [x, y, z] = near.at.subarray(i * 3, i * 3 + 3);
    return Math.abs(x - near.middle[0]) < 0.14 && y < lip[1] && z > joint[2] + 0.45 * long;
  });
  // how high the lower lip is above the edge of the chin
  const clear = strengths => {
    const at = posed(near, table, strengths);
    return middle(strengths)[1] - chin.reduce((low, i) => Math.min(low, at[i * 3 + 1]), Infinity);
  };

  const drop = angle => {
    jaw[3] = angle;
    const down = minus(middle(OPEN), lip), closed = back(turn([angle, 0, 0]));
    for (const [side, k] of SIDES) {
      if (!lips.has(`${side}LowerLipA`)) continue;
      const corner = lips.move('open', `${side}SideLip`), deep = far => Math.pow(1 - far * far, ROUND);
      const way = far => [k * wide * curve(0, WAYS.open.LowerLipA[0], WAYS.open.SideLip[0], far),
        ...[1, 2].map(c => down[c] * deep(far) + corner[c] * (1 - deep(far)))];
      const names = ['A', 'B'].map(e => `${side}LowerLip${e}`), like = names.map(name => (lips.has(name) ? way(lips.far(lips.place(name)[0])) : NONE));
      const found = fit(lips.edges[`${side}LowerLip`], down, corner, like, point => way(point.far));
      names.forEach((name, e) => {
        if (!lips.has(name)) return;
        const at = lips.place(name), to = plus(at, found[e]);
        to[1] = Math.max(to[1], lip[1] + down[1] + 0.03 * size);
        const [x, y, z] = minus(turned(closed, minus(to, joint)), minus(at, joint));    // (what is left for the lip's joint, which the jaw takes along)
        lips.set('open', name, [k * clamp(k * x, -0.05 * wide, 0.2 * wide), clamp(y, -0.08 * size, 0.14 * size), clamp(z, -0.12 * size, 0.12 * size)]);
      });
    }
  };

  // as far as it takes for the mouth to be half as high as it is large, but the lip has to stay clear of the edge of the chin
  let angle = Math.min(Math.asin(clamp(HIGH * size / long, 0, 0.9)), MOST);
  const free = Math.min(clear(REST), 9), wanted = Math.max(0.36 * free, Math.min(0.09, 0.6 * free));
  for (let k = 0; k < 24; k++) {
    jaw[3] = angle;
    if (clear(OPEN) >= wanted) break;
    angle *= 0.95;
  }

  // less where a coat comes through the floor of the mouth, or the mouth's own hollow through the cheeks: a few have a very large one
  const calm = through(lips, REST), row = lips.move('open', 'LowerTeeth'), teeth = near.lower.concat(near.lowerGum);
  const bitten = strengths => (!lips.has('LowerTeeth') ? 0 : Math.min(...[[0, 0], [0, -0.1], [0.07, -0.07], [0.1, 0], [0, -0.2]].map(([y, z]) => {
    row[1] = y * size; row[2] = z * size;
    const count = through(lips, strengths, teeth, 0.03);
    row[1] = row[2] = 0;
    return count;
  })));
  const faults = part => {
    drop(angle * part);
    return [OPEN, WIDE_OPEN].reduce((sum, strengths) =>
      sum + Math.max(0, through(lips, strengths) - calm) + bitten(strengths) + 3 * Math.max(0, clothes(near, table, strengths) - 2), 0);
  };
  const first = faults(1);
  if (first > FAULTS) {
    const tried = [[1, first], ...[0.95, 0.9, 0.85, 0.8, 0.75, 0.7, 0.65, 0.6].map(part => [part, faults(part)])], best = Math.min(...tried.map(one => one[1]));
    if (best < 0.45 * first) angle *= tried.find(one => one[1] <= Math.max(40, 1.3 * best))[0];
  }
  drop(angle);
}

module.exports = { openJaw, through };
