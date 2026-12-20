'use strict';

// Trainer, expected name, 1-based party slot, expected original national number
// (0 for a free slot), base species, level if new. Preserve every existing Shadow.
const bosses = {
  colosseum: [
    ['t162', 'Miror B.', 6, 0, 319, 31],       // Sharpedo joins his rain team
    ['t196', 'Skrub', 5, 0, 303, 36],         // Mawile
    ['t211', 'Dakim', 5, 323, 323],           // Camerupt
    ['t326', 'Venus', 4, 354, 354],           // Banette
    ['t403', 'Ein', 3, 334, 334],             // Altaria
    ['t425', 'Gonzap', 3, 127, 127],          // Pinsir
    ['t437', 'Nascour', 2, 282, 282],         // Gardevoir
    ['t439', 'Evice', 2, 373, 373],           // Salamence
    ['t378', 'Agnol', 3, 302, 302],           // Sableye
    ['t472', 'Fein', 4, 310, 310]             // Manectric
  ],
  xd: [
    ['1:61', 'Lovrina', 1, 370, 531],         // Audino
    ['1:87', 'Exol', 3, 303, 303],            // original Shadow Mawile
    ['1:104', 'Snattle', 6, 0, 302, 26],      // Sableye
    ['1:134', 'Miror B.', 6, 0, 15, 26],      // Beedrill
    ['1:165', 'Gorigan', 4, 217, 214],        // Heracross
    ['1:173', 'Lovrina', 1, 282, 282],        // Gardevoir
    ['1:191', 'Snattle', 3, 212, 212],        // Scizor
    ['1:193', 'Ardos', 2, 65, 65],            // Alakazam
    ['1:194', 'Gorigan', 3, 306, 306],        // Aggron
    ['1:196', 'Eldes', 3, 373, 373],          // original Shadow Salamence
    ['1:221', 'Miror B.', 5, 272, 260]        // Swampert
  ]
};

// Trainer-specific choices use the ordinary species, never a permanent Mega form.
// Moves use National IDs, mapped into each game's own numbering at build time.
const aceMoves = {
  15: [41, 228, 116, 31], 65: [94, 105, 115, 247], 127: [404, 280, 14, 157],
  212: [404, 418, 14, 332], 214: [42, 280, 332, 203], 260: [127, 89, 8, 182], 282: [94, 345, 347, 115],
  302: [185, 425, 109, 252], 303: [44, 232, 313, 310], 306: [157, 231, 89, 182],
  310: [85, 53, 86, 182], 319: [44, 453, 184, 423], 323: [222, 52, 157, 133],
  334: [225, 332, 219, 349], 354: [247, 425, 261, 282], 373: [337, 332, 53, 182],
  531: [3, 574, 270, 45]
};
// Use general Shadow attacks, never moves exclusive to XD-001 or the three birds.
const shadowMoves = {
  15: [357, 371], 65: [362, 370, 368], 214: [358, 371], 260: [358, 362, 371],
  282: [361, 370, 368], 302: [360, 370], 306: [358, 368, 371],
  212: [358, 372, 371], 531: [356, 369]
};
const protectedTeams = {
  colosseum: new Set(['t779', 't780']), // Skrub's scripted fight and Eagun
  xd: new Set(['1:1','1:9','1:10','1:17','1:28','1:199','1:200','1:222'])
};
// Legendaries, mythicals, Ultra Beasts, Cosmog's line and special event forms.
// These may remain in a trainer's team but can never enter the replacement pool.
function exceptional(n) {
  return !n || n > 806 || [[144,146],[150,151],[243,245],[249,251],[377,386],
    [480,494],[638,649],[716,721],[772,773],[785,806]].some(([a,b]) => n>=a && n<=b);
}
function signature(t, n, index) {
  if (t.name === 'Miror B.' && [270,271,272].includes(n)) return true;
  if (t.name === 'Chobin' && [191,192].includes(n)) return true;
  if (t.name === 'Gonzap' && n === 227) return true;
  if (t.name === 'Justy' && n === 299) return true;
  if (t.name === 'Zook' && n === 335) return true;
  if (t.name === 'Willie' && index === 0 && [263,264].includes(n)) return true;
  if (t.name === 'Eagun' && [25,26,172].includes(n)) return true;
  return false;
}

module.exports = { bosses, aceMoves, shadowMoves, protectedTeams, exceptional, signature };
