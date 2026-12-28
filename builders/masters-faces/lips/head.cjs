// The head out of a trainer's .glb, in the game's units: the joints with their names, places and parents, and the points and triangles of each part.
const UNITS = 10;                                       // of the game in a metre
const FIRST = 2;                                        // joints that a battle model has above those of the .glb
const NUMBERS = { 5123: [2, 'readUInt16LE'], 5125: [4, 'readUInt32LE'], 5126: [4, 'readFloatLE'] };
// slips of the pen in the names of seven files
const MEANT = {
  RUpperRipA: 'RUpperLipA', RLowerRipA: 'RLowerLipA', RSideRip: 'RSideLip', RRowerLipA: 'RLowerLipA',
  LUpperLip: 'LUpperLipA', RUpperLip: 'RUpperLipA', LLowerLip: 'LLowerLipA', RLowerLip: 'RLowerLipA',
};

function numbers({ json, bin }, index, size) {
  const { bufferView, byteOffset = 0, componentType, count } = json.accessors[index], [bytes, read] = NUMBERS[componentType];
  const start = (json.bufferViews[bufferView].byteOffset || 0) + byteOffset;
  return Float64Array.from({ length: count * size }, (_, i) => bin[read](start + i * bytes));
}

function readHead(glb) {
  const { nodes, skins, meshes, materials } = glb.json, own = skins[0].joints, above = new Map(), places = new Map();
  nodes.forEach((node, k) => (node.children || []).forEach(child => above.set(child, k)));
  const place = k => {
    if (!places.has(k)) {
      const from = above.has(k) ? place(above.get(k)) : [0, 0, 0];
      places.set(k, (nodes[k].translation || [0, 0, 0]).map((v, i) => v * UNITS + from[i]));
    }
    return places.get(k);
  };
  const number = new Map(own.map((k, i) => [k, i + FIRST])), names = [null, null, ...own.map(k => nodes[k].name)], no = {};
  names.forEach((name, j) => {
    const meant = MEANT[name] && !names.includes(MEANT[name]) ? MEANT[name] : name;
    if (meant && !(meant in no)) no[meant] = j;
  });
  return {
    no,                                                 // name -> the joint's number in the battle model
    joints: names.length,
    places: [[0, 0, 0], [0, 0, 0], ...own.map(place)],
    parents: [-1, 0, ...own.map(k => number.get(above.get(k)) ?? FIRST - 1)],
    parts: meshes[0].primitives.map(({ material, attributes, indices }) => ({
      name: (materials[material].name || '').split('_').pop().toLowerCase(),
      at: numbers(glb, attributes.POSITION, 3).map(v => v * UNITS),
      joint: numbers(glb, attributes.JOINTS_0, 4).map(j => j + FIRST),
      weight: numbers(glb, attributes.WEIGHTS_0, 4),
      index: numbers(glb, indices, 1),
    })),
  };
}

module.exports = { readHead };
