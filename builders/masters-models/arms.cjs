'use strict';
// Hands, elbows and forearms out of the legs, the trunk and the head: this body may be thicker, its head larger and its arms shorter than the hero's.
const { mul3, transpose3, apply3, turnBetween, sub, times, dot, cross, size, unit, clamp, about } = require('./geometry.cjs');
const { THICK } = require('./hand.cjs');
const { inSkull } = require('./head.cjs');
const { PLACES, depthIn, onArm, wayOut } = require('./flesh.cjs');
const { bend, raise } = require('./floor.cjs');

const TOUCH = 0.14;                                                     // half a hand's thickness

/** The place of an arm that is deepest in the body: { worst: how deep, way: the direction out, or null where nothing touches, on: where on the arm (1: the
 *  hand), inside: [part of the body, how thick the arm is there], out: inSkull where it is the head }. hero: the picture of the hero's motion (hero.cjs),
 *  heading: which way the hips look */
function deepest(pose, { body, flesh, arms, skull, hands }, hero, heading, side) {
  const { placed } = pose, { arm, fore, hand, fingers } = body.sides[side], h = hands[side], [thin, flat] = h ? h.thick : THICK,
    at = t => onArm(placed[arm], placed[fore], placed[hand], t);
  let worst = 0.03, way = null, on = 1, inside = null, out = null;
  // the hand as thick as this model's is, out to the ends of its fingers: visit(place, half the thickness there)
  const wholeHand = visit => {
    visit(placed[hand], flat);
    for (const j of fingers) {
      const { joint } = body.finger[j], before = placed[body.parents[j]];
      visit(placed[j], joint ? thin : flat);
      if (joint === 2) visit(placed[j].map((v, k) => v + (v - before[k]) * 0.8), thin);
    }
  };
  for (const part of flesh) {
    const line = hero.besides(part, side, 1);
    if (line) wholeHand((p, half) => {
      const deep = depthIn(part, pose, p, heading) + Math.max(TOUCH, half);
      if (deep > worst) { worst = deep; way = line; on = 1; }
    });
    if (part.b < 0 && part.a !== body.hips) continue;                   // (a bag at the side is in the hand's way only)
    PLACES.forEach((t, i) => {
      const deep = depthIn(part, pose, at(t), heading) + arms[side][i], aside = deep > worst && hero.besides(part, side, t);
      if (aside) { worst = deep; way = aside; on = t; inside = [part, arms[side][i]]; }
    });
  }
  if (skull) {
    const visit = (p, half, t) => {
      const got = inSkull(skull, pose, p);
      if (got[0] + half > worst) { worst = got[0] + half; out = got; on = t; way = got[1]; }
    };
    wholeHand((p, half) => visit(p, half, 1));
    PLACES.forEach((t, i) => { if (t >= 0) visit(at(t), arms[side][i], t); });
  }
  return { worst, way, on, inside, out };
}
/** What lands inside a part of the body is moved out on the side where the hero's is. The way out of the head is between straight out and the side the
 *  hero's is on, a little to the hand's own side, and never further than the arm is long. */
function clearHands(pose, model, hero, heading) {
  const { turned, placed } = pose, { body, skull, hands } = model;
  body.sides.forEach((limb, side) => {
    const { arm, fore, hand } = limb;
    for (let round = 0; round < (skull ? 24 : 12); round++) {
      const { worst: deep, way: aside, on, inside, out } = deepest(pose, model, hero, heading, side);
      if (!aside) break;
      let way = aside, worst = deep;
      if (out) {
        const line = hero.besidesHead(skull.joint === body.find('Head') ? 'Head' : 'Neck', apply3(turned[skull.joint], unit(skull.at)), side, on);
        [way, worst] = outOfHead(pose, skull, limb, out, line, deep);
      }
      if (on === 1) {
        if (!bend(pose, arm, fore, hand, placed[hand].map((v, k) => v + way[k] * worst))) break;
      } else {                                                          // elbow and hand share the way, so that the place between them moves just far enough
        const [to, far] = out ? [way, worst] : wayOut(inside[0], pose, onArm(placed[arm], placed[fore], placed[hand], on), heading, inside[1], way);
        const both = (1 - on) ** 2 + on ** 2, share = on < 0 ? [1 / (1 + on), 0] : [(1 - on) / both, on / both], push = Math.min(far, 1),
          up = sub(placed[fore], placed[arm]), low = sub(placed[hand], placed[fore]), long = size(up);
        const line = unit(up.map((v, k) => v + to[k] * push * share[0])), elbow = placed[arm].map((v, k) => v + line[k] * long),
          end = placed[hand].map((v, k) => v + to[k] * push * share[1]);
        turned[arm] = mul3(turnBetween(unit(up), line), turned[arm]);
        turned[fore] = mul3(turnBetween(unit(low), unit(sub(end, elbow))), turned[fore]);
      }
      pose.follow(arm);
      if (skull) raise(pose, limb, hands[side], 1);                     // (never out of a leg into the floor)
    }
  });
}
/** the way out of the head and how far; out: inSkull, line: the side the hero's is on */
function outOfHead({ turned, placed }, skull, { side, arm, fore, hand }, out, line, deep) {
  const own = apply3(turned[skull.joint], [skull.left * (side === 'R' ? -1 : 1), 0, 0]), aside = line || [0, 0, 0],
    way = out[1].map((v, k) => v * out[2] + aside[k] * 0.6 + own[k] * 0.25);
  const reach = sub(placed[hand], placed[arm]), far = size(reach), whole = size(sub(placed[fore], placed[arm])) + size(sub(placed[hand], placed[fore]));
  const full = clamp((far / whole - 0.9) / 0.09, 0, 1), beyond = Math.max(0, dot(way, reach) / far) * full,
    to = unit(way.map((v, k) => v - reach[k] / far * beyond));
  return [to, Math.min(0.6, deep / Math.max(0.35, dot(to, out[1])))];
}

const SUNK = 0.5, SWINGS = 24;
/** A short arm on a broad body does not reach across it, and what is pushed out on the far side stays inside. What is still deeper in the trunk than
 *  clothes give way is swung about the shoulder, round the trunk to the arm's own side, just as far as it takes to lie on it. */
function swingOut(pose, { body, flesh, arms }, heading) {
  const { turned, placed } = pose, trunk = flesh.filter(part => part.b >= 0 && /^(Hips|Spine1)$/.test(body.names[part.a])),
    chest = trunk.find(part => body.names[part.a] === 'Spine1');
  const up = apply3(turned[chest.a], chest.line), level = v => sub(v, times(up, dot(v, up)));
  body.sides.forEach(({ arm, fore, hand }, side) => {
    const from = placed[arm], elbow = sub(placed[fore], from), wrist = sub(placed[hand], from), way = level(wrist),
      own = level(sub(from, placed[body.sides[1 - side].arm]));
    if (size(way) < 0.3 || size(own) < 0.3) return;
    const deep = angle => {
      const turn = about(up, angle), e = apply3(turn, elbow).map((v, k) => v + from[k]), h = apply3(turn, wrist).map((v, k) => v + from[k]);
      let most = -9;
      for (const part of trunk) {
        PLACES.forEach((t, i) => { if (t >= 0) most = Math.max(most, depthIn(part, pose, onArm(from, e, h, t), heading) + arms[side][i]); });
        most = Math.max(most, depthIn(part, pose, h, heading) + TOUCH);
      }
      return most;
    };
    let was = deep(0);
    if (was <= SUNK) return;
    const full = Math.atan2(dot(cross(way, own), up), dot(way, own));
    let angle = full;
    for (let i = 1; i <= SWINGS; i++) {
      const now = deep(full * i / SWINGS);
      if (now <= SUNK) { angle = full * (i - 1 + (was - SUNK) / (was - now)) / SWINGS; break; }
      was = now;
    }
    const turn = about(up, angle);
    for (const [j, along] of [[arm, false], ...body.followers(arm)]) if (!along) turned[j] = mul3(turn, turned[j]);      // (hand and fingers go along)
    pose.follow(arm);
  });
}

/** the turn back of a hand that is bent against its forearm further than a closed sleeve lets it, or null; along, turn: how forearm and hand are turned */
function tooFar(body, h, fore, along, turn) {
  const line = unit(apply3(along, sub(body.at(h.hand), body.at(fore)))), v = apply3(mul3(turn, transpose3(along)), line),
    angle = Math.acos(clamp(dot(line, v), -1, 1)), side = cross(v, line);
  return angle > h.stiff && size(side) > 1e-4 ? about(unit(side), angle - h.stiff) : null;
}
/** the hands of closed sleeves turned back where the arm was moved, with all that is on them */
function inSleeves({ body, turned, placed }, hands) {
  body.sides.forEach(({ fore, hand }, i) => {
    const h = hands[i], back = h && h.stiff ? tooFar(body, h, fore, turned[fore], turned[hand]) : null, at = placed[hand];
    if (!back) return;
    turned[hand] = mul3(back, turned[hand]);
    for (const [j] of body.followers(hand)) {
      turned[j] = mul3(back, turned[j]);
      placed[j] = apply3(back, sub(placed[j], at)).map((v, k) => v + at[k]);
    }
  });
}

module.exports = { deepest, clearHands, swingOut, tooFar, inSleeves };
