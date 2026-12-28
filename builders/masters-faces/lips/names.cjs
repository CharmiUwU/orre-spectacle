// The joints of a face that move with its mouth, by their names in the source models.
const CORE = ['LowerJaw', 'LowerLip', 'LLowerLipA', 'RLowerLipA', 'LowerTeeth', 'UpperLip', 'LUpperLipA', 'RUpperLipA', 'UpperTeeth', 'LSideLip', 'RSideLip'];
const NEEDED = ['LowerJaw', 'LowerLip', 'UpperLip', 'LSideLip', 'RSideLip'];
const RING = ['RSideLip', 'RUpperLipA', 'UpperLip', 'LUpperLipA', 'LSideLip', 'LLowerLipA', 'LowerLip', 'RLowerLipA'];
const ON_JAW = /^[LR]?Lower(Lip|Teeth)/;
const MORE = /^[LR](Upper|Lower)LipB$/;                 // two trainers have four joints more in the lips
const WALLS = /^Teeth[AB]$/;                            // one has two walls of teeth for a grin, which go back into the head when the mouth opens
const BROWS = /^(L_|R_|L|R)?(Side|Center)?(Mayu|Eyebrows?|Brow|Blow)[0-9A-C]?$/i;       // two hundred have joints for the brows

module.exports = { CORE, NEEDED, RING, ON_JAW, MORE, WALLS, BROWS };
