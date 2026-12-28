'use strict';
// The body in the pictures of a motion, without what hangs on it: every joint takes the turn of the hero's, then hands and feet are brought to the floor and
// arms out of the body.
const { mul3, transpose3, apply3, I3, add, sub, times, dot, unit, about, axisAngle, part, placeOf } = require('./geometry.cjs');
const { Pose } = require('./body.cjs');
const { plant, layFingers, rise } = require('./floor.cjs');
const { tooFar, inSleeves } = require('./arms.cjs');
const { steady } = require('./steady.cjs');

// each finger joint's share of the turn of the hero's one joint, in a motion that is none of the battle's
const THUMB = [0.4, 0.35, 0.25], FINGER = [0.55, 0.55, 0.4];
/** that share for a joint of body.finger */
const shareOf = ({ thumb, joint }) => (thumb ? THUMB : FINGER)[joint];

/** how far a turn goes about an axis */
function twist(r, axis) {
  const [own, angle] = axisAngle(r), out = 2 * Math.atan2(dot(own, axis) * Math.sin(angle / 2), Math.cos(angle / 2));
  return out > Math.PI ? out - 2 * Math.PI : out < -Math.PI ? out + 2 * Math.PI : out;
}
/** how a joint of the body is turned: as the hero's, along which it is laid at rest */
function bodyTurn({ body, hands }, { lay }, picture, { turned }, j) {
  const role = body.role[j], [, side, limb] = /^([LR])(ForeArm|Hand)$/.exec(role) || [], turn = mul3(picture.turn(role), mul3(lay[j], body.turns[j]));
  if (!limb) return turn;
  const i = 'LR'.indexOf(side), { fore, hand } = body.sides[i], h = hands[i];
  if (limb === 'Hand') {                                                // in a closed sleeve it bends no further than the cloth lets it
    const back = h && h.stiff ? tooFar(body, h, fore, turned[fore], turn) : null;
    return back ? mul3(back, turn) : turn;
  }
  const wrist = mul3(picture.turn(`${side}Hand`), lay[hand]), arm = mul3(picture.turn(role), lay[j]),
    line = unit(apply3(arm, sub(body.at(hand), body.at(fore))));
  return mul3(about(line, twist(mul3(wrist, transpose3(arm)), line) / 2), turn);      // (half of the wrist's twist is the forearm's)
}
/** how a joint of a finger is turned in a motion that is none of the battle's: it bends with the hero's one joint of four fingers, or that of the thumb */
function bent(picture, finger, lay, above) {
  const curl = mul3(transpose3(picture.turn(`${finger.side}Hand`)), picture.turn(finger.side + (finger.thumb ? 'Thumb' : 'Fingers')));
  return mul3(above, mul3(transpose3(lay), mul3(part(curl, shareOf(finger)), lay)));
}

/** One picture, the arms as the hero's. model: model.cjs, fitted: hero.cjs, picture: of the hero's motion, fingers: for each hand the turns of its fifteen
 *  joints, or null */
function bodyAt(model, fitted, picture, fingers) {
  const { body, hands, tips, cloth } = model, pose = new Pose(body), { turned, placed } = pose, chest = body.find('Spine1');
  body.names.forEach((name, j) => {
    const above = body.parents[j], up = above >= 0 ? turned[above] : I3, finger = body.finger[j];
    if (body.role[j]) turned[j] = bodyTurn(model, fitted, picture, pose, j);
    else if (finger) {
      const i = 'LR'.indexOf(finger.side), { hand } = body.sides[i];
      turned[j] = fingers ? mul3(turned[hand], fingers[i][finger.index]) : bent(picture, finger, fitted.lay[hand], up);
    } else if (/^[LR]HandTwist/.test(name)) turned[j] = up;
    else turned[j] = body.packStrap(j) ? mul3(turned[chest], body.turns[j]) : mul3(up, body.local[j]);
    if (j === body.hips) placed[j] = add(body.at(j), times(sub(picture.at('Hips'), placeOf(fitted.hero.rest[fitted.hero.roles.Hips])), fitted.scale));
    else placed[j] = above >= 0 ? pose.on(above, body.offset[j]) : body.offset[j];
  });
  plant(pose, tips, hands);
  if (cloth && cloth.least) rise(pose, cloth.least, Math.min(picture.at('LHand')[1], picture.at('RHand')[1]) / Math.max(0.1, picture.at('Hips')[1]));
  return pose;
}
/** All pictures of a motion; fingers: for each picture, or null, standing: what this gave for the standing motion, or null. Gives { poses, standing: what the
 *  arms do in this one (steady.cjs) } */
function bodies(model, fitted, pictures, fingers, standing) {
  const poses = pictures.map((picture, f) => bodyAt(model, fitted, picture, fingers && fingers[f])), own = steady(model, poses, pictures, standing);
  for (const pose of poses) {
    inSleeves(pose, model.hands);
    layFingers(pose, model.hands);
  }
  return { poses, standing: own };
}

module.exports = { shareOf, bodies };
