'use strict';
// What kit.py lays ready for all trainers: the launcher's scripts with launcher.patch in them, the hands of Sword's trainer, and the heroes out of XD.
const fs = require('node:fs');
const path = require('node:path');

const kit = process.env.MASTERS_KIT;
/** a script of the launcher */
const script = name => require(path.join(kit, 'src', `${name}.js`));
/** the battle file of one of XD's heroes: boy, girl or wes */
const hero = name => fs.readFileSync(path.join(kit, `${name}.pkx`));
const shapes = JSON.parse(fs.readFileSync(path.join(kit, 'hand-shapes.json'), 'utf8'));

module.exports = { script, hero, shapes };
