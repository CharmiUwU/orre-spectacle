'use strict';
// What hangs moves softly: averaged over the pictures around each.
const { jointLocal } = require('./kit.cjs').script('hero-retarget');
const { mul3, transpose3, apply3, rotationOf, turnBetween, axisAngle, eulerOf, dot, size, unit, clamp, part } = require('./geometry.cjs');

const SOFT = [1, 2, 3, 4, 3, 2, 1], HALF = SOFT.length >> 1, WHOLE = SOFT.reduce((sum, w) => sum + w, 0);
// Beside an arm or a leg a strip can lie on one side in one picture and on the other in the next. In a throw that passes, but the standing motion goes
// round and round, and the strip would swing to and fro all the time: if it turns by more than this from picture to picture, it stays there where it is on
// the whole.
const SWING = 3 * Math.PI / 180;
const SHORT = 0.2;                                                      // how long a link has to be to point anywhere: a shorter one only hangs

const turnAt = (values, at) => rotationOf(jointLocal([1, 1, 1], Array.from(values.subarray(at + 3, at + 6)), [0, 0, 0]));
const swings = (list, angle) => list.some((v, f) => f > 0 && angle(v, list[f - 1]) > SWING);
const betweenTurns = (a, b) => Math.abs(axisAngle(mul3(a, transpose3(b)))[1]), betweenWays = (a, b) => Math.acos(clamp(dot(unit(a), unit(b)), -1, 1));

/** each loose joint's turn on the one above it, and its place there; values: nine numbers for each joint in each picture, standing: whether this is the
 *  standing motion */
function settle(values, frames, count, loose, standing) {
  loose.forEach((h, j) => {
    if (!h) return;
    const at = f => (f * count + j) * 9, around = (f, k) => clamp(f + k - HALF, 0, frames - 1);
    const turns = Array.from({ length: frames }, (_, f) => turnAt(values, at(f)));
    const places = Array.from({ length: frames }, (_, f) => Array.from(values.subarray(at(f) + 6, at(f) + 9)));
    const soft = turns.map((own, f) => {
      let turn = own, sum = SOFT[HALF];
      SOFT.forEach((w, k) => {
        if (k === HALF) return;
        sum += w;
        turn = mul3(part(mul3(turns[around(f, k)], transpose3(turn)), w / sum), turn);
      });
      return turn;
    });
    if (standing && swings(soft, betweenTurns)) soft.fill(turns.reduce((mean, turn, f) => mul3(part(mul3(turn, transpose3(mean)), 1 / (f + 1)), mean)));
    for (let f = 0; f < frames; f++) {
      values.set(eulerOf(soft[f]), at(f) + 3);
      for (let k = 0; k < 3; k++) values[at(f) + 6 + k] = SOFT.reduce((s, w, i) => s + w * places[around(f, i)][k], 0) / WHOLE;
    }
  });
}

/** The same for skirts and coats laid over the legs. Their strips have several links, and from one picture to the next a link may lie on another side of a
 *  shin that is thrown back: so not the turns are averaged, each against the link above it, whose mean may point anywhere, but the ways the links point,
 *  against the hips. The first of them may hang on a loose joint, which settle has turned since. model: model.cjs, kept: for each picture { hips: how they
 *  are turned, turned: how all joints were, laid: the cloth (lay.cjs) } */
function settleCloth(values, { body, falls, cloth }, kept, standing) {
  const count = body.names.length, hangs = new Set(falls), soft = new Map();
  const turnOf = (j, f) => {
    if (soft.has(j)) return soft.get(j)[f];
    return hangs.has(j) ? mul3(turnOf(body.parents[j], f), turnAt(values, (f * count + j) * 9)) : kept[f].turned[j];
  };
  for (const { joint: j, up, arm } of cloth.nodes) {
    const ways = kept.map(({ hips, laid }) => apply3(transpose3(hips), unit(apply3(laid.turned[j], arm)))), short = size(arm) < SHORT;
    const mean = ways.map((_, f) => {
      const near = SOFT.map((_, k) => ways[clamp(f + k - HALF, 0, kept.length - 1)]);
      return SOFT.reduce((s, w, k) => s.map((v, i) => v + w * near[k][i]), [0, 0, 0]);
    });
    if (standing && !short && swings(mean, betweenWays)) mean.fill(ways.reduce((s, way) => s.map((v, i) => v + way[i])));
    const turns = kept.map(({ hips, laid }, f) => {
      const hung = laid.hung[j], way = mean[f];
      let turn = laid.turned[j];
      if (short) turn = hung;
      else if (size(way) > 1e-3) turn = mul3(turnBetween(unit(apply3(hung, arm)), unit(apply3(hips, way))), hung);
      values.set(eulerOf(mul3(transpose3(turnOf(up, f)), turn)), (f * count + j) * 9 + 3);
      return turn;
    });
    soft.set(j, turns);
  }
}

module.exports = { settle, settleCloth };
