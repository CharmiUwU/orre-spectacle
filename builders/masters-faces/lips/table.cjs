// lips.bin: how the mouth of one trainer moves. "MLIP", 1, how many joints its battle model has, how many of them move (m), 8 shapes; the m joints; for each of
// them the place in this list of the one above it, or -1; then for each shape and each of the m joints a way and a turn, six 32-bit numbers. Little-endian.
// What differs from face to face is measured on its own: how far the jaw may turn before the lip comes near the edge of the chin, how the lips run along the
// face, and where the teeth have to go so that they stay behind lips and skin in every mix of the shapes.
const { room, makeRound, makeBroad, keepShut } = require('./corners.cjs');
const { readHead } = require('./head.cjs');
const { openJaw } = require('./jaw.cjs');
const { NEEDED, BROWS, WALLS } = require('./names.cjs');
const { SHAPES } = require('./shapes.cjs');
const { forward } = require('./skin.cjs');
const { placeTeeth } = require('./teeth.cjs');
const { clamp } = require('./vectors.cjs');
const { FRONT, seen } = require('./views.cjs');
const { WAYS, Lips } = require('./ways.cjs');

const LIFT = 0.07;                                      // how far brows go up
const WALLS_BACK = -1.4;                                // how far walls of teeth go into the head

// brows with joints of their own go up a little, over the forehead
function liftBrows({ head, names, table }) {
  const brows = new Set(names.map((_, i) => i).filter(i => BROWS.test(names[i]))), skin = [], at = [];
  if (!brows.size) return;
  for (const { name, at: points, joint, weight, index } of head.parts) {
    if (!/face|skin|body|head/.test(name)) continue;
    const first = at.length / 3, still = i => [0, 1, 2, 3].every(k => !(weight[i * 4 + k] > 0 && brows.has(table.own[joint[i * 4 + k]])));
    for (let t = 0; t < index.length; t += 3) {
      const corners = [index[t], index[t + 1], index[t + 2]];
      if (corners.every(still)) skin.push(...corners.map(i => first + i));
    }
    for (const v of points) at.push(v);
  }
  for (const i of brows) {
    const [x, y, z] = table.rest[i], [from, to] = [y, y + LIFT].map(height => forward({ skin, at }, x, height, z, 0.03));
    const way = table.move[SHAPES.indexOf('brows')][i];
    way[1] = LIFT;
    way[2] = from === null || to === null ? 0 : clamp(to - from, -LIFT, 0.5 * LIFT);
  }
}

// the file, or nothing for a mouth without joints or one behind a mask or a scarf
function lipsTable(glb, joints) {
  const head = readHead(glb);
  if (head.joints !== joints) throw new Error('the battle model has other joints than the .glb');
  if (NEEDED.some(name => !(name in head.no))) return null;
  const lips = new Lips(head), apart = room(lips), { list, up, move } = lips.table;
  for (const shape in WAYS) lips.give(shape, shape === 'wide' || shape === 'smile' ? apart : 1);
  for (const name of lips.names) if (WALLS.test(name)) lips.move('open', name)[2] = WALLS_BACK;
  openJaw(lips);
  makeRound(lips);
  makeBroad(lips, apart);
  keepShut(lips);
  const { mouth, open } = seen(lips.near, lips.table, 'open raised', FRONT, []);
  if (mouth / open < 0.05) return null;
  placeTeeth(lips);
  liftBrows(lips);
  const file = Buffer.alloc(20 + 8 * list.length + 24 * SHAPES.length * list.length);
  file.write('MLIP');
  [1, joints, list.length, SHAPES.length, ...list, ...up].forEach((v, k) => file.writeInt32LE(v, 4 + 4 * k));
  move.flat(2).forEach((v, k) => file.writeFloatLE(v, 20 + 8 * list.length + 4 * k));
  return file;
}

module.exports = { lipsTable };
