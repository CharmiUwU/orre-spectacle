// How a trainer stands: for every joint of the battle model its name in the source model and, in the first picture of the standing motion, where it is and
// how it is turned (4 x 4 numbers, column by column).
const STANDING = 0;

function multiply(a, b) {
  const product = new Array(16);
  for (let c = 0; c < 4; c++) for (let r = 0; r < 4; r++)
    product[c * 4 + r] = a[r] * b[c * 4] + a[4 + r] * b[c * 4 + 1] + a[8 + r] * b[c * 4 + 2] + a[12 + r] * b[c * 4 + 3];
  return product;
}

// file: the battle model as it is; colosseum: the same in the older game's layout, which the launcher reads; joints: its joints
function standing({ json }, file, colosseum, joints, { slotClip, parseClip, jointLocal }) {
  const names = [null, null, ...json.skins[0].joints.map(node => json.nodes[node].name)];      // (two joints of the game stand above the model's own)
  const { values } = parseClip(colosseum, slotClip(file, STANDING)), world = [];
  joints.forEach(({ parent }, j) => {
    const local = jointLocal(...[0, 3, 6].map(k => Array.from(values.subarray(j * 9 + k, j * 9 + k + 3))));
    world.push(parent >= 0 ? multiply(world[parent], local) : local);
  });
  return { names, world };
}

module.exports = { standing };
