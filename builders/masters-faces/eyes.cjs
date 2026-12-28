// eyes.bin: the other faces of a trainer. A face is one picture of sixteen, four by four, and the model shows the first of them; the others are the same face
// with other eyes and brows. "MEYE", 2, how many joints and how many parts the battle model has, how many of the parts are the face (n); for each of these
// its number and how many meshes it has; twelve cells of the picture (-1: it has no such face); 1 where the body has the girl's motions; and a bit for each
// cell that has shut eyes. All 32-bit, little-endian.
const { createHash } = require('node:crypto');
const fs = require('node:fs');
const path = require('node:path');

const PICTURE = /(^|[\\/])(face|eye|iris)\.png$/i;
const CELLS = ['half shut', 'shut', 'resolute', 'laughing', 'troubled', 'startled', 'left', 'right', 'down', 'wink', 'angry', 'soft'];
const LAUGHING = 1 << CELLS.indexOf('laughing'), TROUBLED = 1 << CELLS.indexOf('troubled');

// Which cell is which was looked at for every picture. A line of sheets.txt: the MD5 of its RGBA pixels, twelve cells as row and column, then g where the
// laughing eyes are shut and s where the troubled ones are, and a trainer who has it
const SHEETS = new Map(fs.readFileSync(path.join(__dirname, 'sheets.txt'), 'utf8').trim().split('\n').map(line => {
  const [key, ...words] = line.split(' '), marks = words[CELLS.length];
  return [key, {
    cells: words.slice(0, CELLS.length).map(cell => (cell === '--' ? -1 : 4 * +cell[0] + +cell[1])),
    shut: (marks.includes('g') ? LAUGHING : 0) | (marks.includes('s') ? TROUBLED : 0),
  }];
}));

// the file, or nothing for a model without such a face, or with one whose eyes are always shut
function eyesTable({ json, bin }, battle, girl, decodePng) {
  const parts = json.meshes[0].primitives, triangles = parts.map(part => json.accessors[part.indices].count / 3);
  const image = ({ material }) => json.images[json.textures[json.materials[material].pbrMetallicRoughness.baseColorTexture.index].source];
  // of all that is drawn with the picture the face is the material with the most triangles: glasses and masks lie on it too
  const named = new Map();
  parts.forEach((part, i) => {
    if (!PICTURE.test(image(part).name)) return;
    const { name } = json.materials[part.material];
    named.set(name, [...(named.get(name) || []), i]);
  });
  const all = list => list.reduce((sum, i) => sum + triangles[i], 0), [face] = [...named.values()].sort((a, b) => all(b) - all(a));
  if (!face) return null;
  const { byteOffset = 0, byteLength } = json.bufferViews[image(parts[face[0]]).bufferView];
  const { rgba } = decodePng(Buffer.from(bin.subarray(byteOffset, byteOffset + byteLength)), { maxSide: 8192 });
  const sheet = SHEETS.get(createHash('md5').update(rgba).digest('hex'));
  if (!sheet) throw new Error('the face is not one of the pictures in sheets.txt');
  if (sheet.cells.every(cell => cell < 0)) return null;
  // the battle model has the same parts in the same order, and behind them those that write only the depth of glass and veils
  const depthOnly = ({ pe }) => pe && pe.blendType === 1 && pe.srcFactor === 0 && pe.dstFactor === 1;
  const shapes = battle.shapes.filter(({ material }) => !depthOnly(battle.materials[material])), meshes = [], drawn = [];
  for (const { material, index } of shapes) {
    meshes[material] = (meshes[material] || 0) + 1;
    drawn[material] = (drawn[material] || 0) + index.length / 3;
  }
  if (drawn.length !== parts.length || triangles.some((count, i) => count !== drawn[i])) throw new Error('the battle model has other parts than the .glb');
  const beside = v => v - Math.floor(v) > 0.27 && v - Math.floor(v) < 0.9999;
  if (shapes.some(({ material, uv }) => face.includes(material) && uv[0].some(beside))) throw new Error('the face does not show the first cell of its picture');
  const numbers = [2, battle.joints.length, battle.materials.length, face.length, ...face.flatMap(i => [i, meshes[i]]),
    ...sheet.cells, girl ? 1 : 0, sheet.shut];
  const file = Buffer.alloc(4 + 4 * numbers.length);
  file.write('MEYE');
  numbers.forEach((v, k) => file.writeInt32LE(v, 4 + 4 * k));
  return file;
}

module.exports = { eyesTable };
