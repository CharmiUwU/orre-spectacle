'use strict';
// All that the motions need to know about a model; none of it depends on whose motions they are.
const { Body } = require('./body.cjs');
const { handsOf, ballOf } = require('./hands.cjs');
const { closedSleeves } = require('./sleeve.cjs');
const { skullOf } = require('./head.cjs');
const { fleshOf, armsOf } = require('./flesh.cjs');
const { toeTips } = require('./floor.cjs');
const { thingsOf, carried } = require('./carried.cjs');
const { hangingOf } = require('./hanging.cjs');
const { coverLegs } = require('./cover.cjs');
const { clothOf } = require('./cloth.cjs');

/** target: the converted model as the launcher reads it, header: the JSON of its .glb */
function modelOf(target, header) {
  const body = new Body(target, header), palms = closedSleeves(body, body.below(thingsOf(body).map(thing => thing.joint))), hands = handsOf(body, palms),
    things = carried(body, hands);
  const loose = hangingOf(body), above = j => { for (let k = j; k >= 0; k = body.parents[k]) if (loose[k]) return true; return false; };
  for (const j of things.all) loose[j] = null;
  const legs = coverLegs(body, loose), cloth = clothOf(body, loose, legs);
  return {
    body, palms, hands, carried: things, loose, falls: body.names.flatMap((_, j) => (above(j) ? [j] : [])), legs, cloth,
    tips: toeTips(body), arms: armsOf(body), flesh: fleshOf(body, loose), skull: skullOf(body), ball: ballOf(body, hands[1], palms[1]) };
}

module.exports = { modelOf };
