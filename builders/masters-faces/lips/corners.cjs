// What becomes of a round mouth, a broad one and a shut one on this face.
const { through } = require('./jaw.cjs');
const { masked } = require('./near.cjs');
const { REST, frames, mix, posed } = require('./shapes.cjs');
const { breadth } = require('./skin.cjs');
const { minus, plus, turned } = require('./vectors.cjs');
const { BEFORE, EMPTY, blank, paint, wider } = require('./views.cjs');
const { WAYS, SIDES, LIPS } = require('./ways.cjs');

const FEW = 8;                                          // so many places of the small pictures nobody sees
const MIDST = 0.93;                                     // points further out are the corner itself

// which part of their way corners may go apart: only as far as there is face beside them
function room({ near, wide }) {
  const beside = Math.max(0, breadth(near) - wide / 2) / wide;
  return Math.min(1, 0.42 * beside / (WAYS.wide.SideLip[0] + WAYS.smile.SideLip[0]));
}

// A round mouth is only as small as its points let it: none of them may come outside the corner. The lower lip's joints, which an open mouth has further
// apart, come in more. Where an edge hardly follows its joints, or the hollow would come through the cheek or beside the corner of a sad mouth, the whole mouth
// comes in less, and half as much where the rim of a mask would be bent.
function makeRound(lips) {
  const { table, wide } = lips, calm = through(lips, REST), more = text => Math.max(0, through(lips, mix(text)) - calm);
  // the points of each half of a lip from the middle outward: where they were, where they are in a mix, and where the corner is
  const halves = text => {
    const joints = frames(table, mix(text));
    return SIDES.flatMap(([side, k]) => LIPS.map(part => {
      const own = lips.four(side, part);
      return lips.edges[side + part].filter(point => point.far < MIDST).map(({ at, shares }) => {
        let x = at[0];
        shares.forEach((share, c) => {
          if (!share) return;
          const [turn, place] = joints[own[c]];
          x += share * (plus(turned(turn, minus(at, table.rest[own[c]])), place)[0] - at[0]);
        });
        return { from: k * at[0], x: k * x, corner: k * joints[own[3]][1][0] };
      }).sort((p, q) => p.from - q.from);
    }));
  };
  const beyond = text => Math.max(...halves(text).flat().map(point => point.x - point.corner));
  const even = text => halves(text).every(points => points.slice(1).every((point, i) => {
    const apart = point.from - points[i].from;
    return apart < 0.04 * wide || point.x - points[i].x > 0.22 * apart;
  }));

  const make = (small, tuck, pout) => {
    lips.lay('narrow', Object.fromEntries(Object.entries(WAYS.narrow).map(([name, [x, y, z]]) =>
      [name, /A$|Side/.test(name) ? [x * small, y * small, z * small * pout] : [x, y, z * pout]])));
    for (const [side, k] of SIDES) for (const e of ['A', 'B']) {
      const name = `${side}LowerLip${e}`;
      if (lips.has(name)) lips.move('narrow', name)[0] -= k * tuck * wide;
    }
  };
  const sizes = [1, 0.95, 0.9, 0.85, 0.8, 0.75, 0.7, 0.65, 0.6, 0.5, 0.4, 0.3].filter(small => small <= 0.5 || !masked(lips.head)), tried = [];
  search: for (const small of sizes) for (const tuck of small > 0.61 ? [-0.04, 0, 0.03] : [0.03]) for (const pout of [1, 0]) {
    make(small, tuck, pout);
    const fits = Math.max(...['narrow', 'open:0.5 narrow', 'open narrow'].map(beyond)) < 0.03 * wide && even('narrow');
    if (small > 0.61 && !fits) break;
    const sad = more('open:0.5 narrow frown') + more('narrow pressed'), out = more('narrow') + more('open narrow') + (sad > FEW ? sad : 0);
    tried.push({ ways: [small, tuck, pout], out });
    if (out <= FEW) break search;
  }
  const best = Math.min(...tried.map(one => one.out));
  make(...(best < 0.6 * tried[0].out ? tried.find(one => one.out <= Math.max(FEW, 1.3 * best)) : tried[0]).ways);
}

// The corners of a wide mouth go apart less where the hollow would come through the cheek beside them in a wide smile, more than in the smile alone.
function makeBroad(lips, part) {
  const calm = through(lips, REST), count = text => through(lips, mix(text));
  const burst = () => ['smile', 'open smile'].reduce((sum, smile) => sum + Math.max(0, count(`${smile} wide`) - Math.max(calm, count(smile))), 0);
  const first = burst(), tried = [[1, first]];
  if (first <= FEW) return;
  for (const less of [0.85, 0.7, 0.55, 0.4, 0.25]) {
    lips.give('wide', part * less);
    tried.push([less, burst()]);
    if (tried[tried.length - 1][1] <= FEW) break;
  }
  const least = Math.min(...tried.map(one => one[1]));
  lips.give('wide', part * (least < 0.6 * first ? tried.find(one => one[1] <= Math.max(FEW, 1.3 * least))[0] : 1));
}

// A shut mouth stays shut while its corners move: where the points of the two lips do not go quite the same way, the lower lip closes on the upper one.
function keepShut(lips) {
  const { near, table, wide, size, names } = lips, fine = 256, lower = names.filter(name => /LowerLip/.test(name));
  const slit = strengths => {
    const at = posed(near, table, strengths);
    let sum = 0;
    for (const view of BEFORE) {
      const picture = lots => lots.reduce((map, lot) => paint(map, at, lot, view, near.middle, 0.72 * wide, fine), blank(fine));
      const skin = picture([near.skin, near.other]), mouth = picture([near.hollow, near.upper, near.lower]);
      const around = wider(wider(picture([near.gate]), fine), fine);
      for (let i = 0; i < skin.length; i++) if (around[i] > EMPTY && mouth[i] > skin[i] + 0.001) sum++;
    }
    return sum;
  };
  const still = slit(REST);
  for (const shape of ['wide', 'narrow', 'smile', 'frown']) {
    const moves = lower.map(name => lips.move(shape, name)), from = moves.map(move => move[1]);
    const lift = up => moves.forEach((move, k) => { move[1] = from[k] + up * size; });
    let least = slit(mix(shape)), best = 0;
    for (let up = 0.012; up < 0.065 && least > still + 15; up += 0.012) {
      lift(up);
      const now = slit(mix(shape));
      if (now < least) { least = now; best = up; }
    }
    lift(best);
  }
}

module.exports = { FEW, room, makeRound, makeBroad, keepShut };
