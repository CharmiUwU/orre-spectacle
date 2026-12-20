'use strict';
const assert=require('node:assert/strict');

// One-based party positions and National Dex numbers. An authored lineup
// changes only the listed partners. The rest retain their original roles.
const chapters={
  colosseum:{
    t10:[2,396], t11:[2,397],                     // Willie, Starly to Staravia
    t12:[2,399], t13:[2,399], t14:[2,400],         // Folly, Bidoof to Bibarel
    t15:[1,562], t16:[2,563],                      // Trudly, Yamask to Cofagrigus
    t163:[4,419], t165:[5,695],                    // Miror B. keeps his Ludicolo
    t196:[2,692,3,524],t197:[2,693,3,525],t199:[2,693,3,526],
    t211:[2,437,3,472],                            // Dakim's partners can avoid Ground attacks
    t212:[3,437,4,537],t214:[2,437,4,472],
    t326:[2,678,3,549],t327:[2,549,4,678],t329:[2,678,3,549],
    t378:[2,571,4,681],                            // Agnol, illusions and stance changes
    t403:[2,479,4,419],t404:[2,479,3,423],t406:[2,423,3,479],
    t425:[2,687,4,675],t426:[2,687,4,675,6,625],
    t437:[3,561,4,623],                            // Keep Nascour's Metagross
    t439:[3,620,4,625],                            // Keep Evice's Slaking and Slowking
    t472:[2,589,3,594]                         // Fein, Escavalier and Alomomola
  },
  xd:{
    '1:8':[1,399],'1:146':[1,400],                 // Aferd's Bidoof grows up
    '1:11':[1,580],'1:12':[1,731],
    '1:18':[2,746],'1:124':[2,746],                // Chobin's fish learns Schooling
    '1:125':[2,746,3,397],'1:127':[2,746,3,397],
    '1:166':[2,746,3,398],'1:167':[2,746,3,398],
    // The six brothers. Each family follows the same trainer across the
    // Lab, Phenac and their level 50 battles, even after the first snag.
    '1:33':[2,498],'1:112':[2,499],'1:203':[2,500],
    '1:34':[1,418],'1:113':[1,418],'1:204':[1,419],
    '1:35':[2,519],'1:114':[2,519],'1:205':[2,521],
    '1:36':[2,403],'1:115':[2,404],'1:206':[2,405],
    '1:37':[1,568],'1:116':[1,568],'1:207':[1,569],
    '1:38':[1,387,2,590],'1:117':[1,388,2,590],'1:208':[1,389,2,591],
    '1:61':[2,669], '1:173':[2,671],               // Lovrina, Flabébé to Florges
    '1:87':[1,441,2,528],
    '1:104':[1,458,2,536], '1:191':[1,437,2,537],
    '1:145':[1,587,2,624],'1:147':[2,627,3,550],
    '1:165':[1,533,2,613], '1:194':[1,534,2,614],
    '1:193':[3,693], '1:196':[1,743],
    '1:201':[1,596,2,398,3,655]
  }
};

// Story editor stages are the disc's "before snag" and "already snagged"
// variants. Match survivors in order even when a missing slot shifts the team.
function rematches(data) {
  const byKey=new Map(data.trainers.map(t=>[t.key,t])), pairs=new Map();
  for (const area of data.places) for (const room of area.rooms)
    for (const card of room.cards) for (const {keys} of card.stages) {
      if (keys.length!==2) continue;
      const [from,to]=keys, a=byKey.get(from), b=byKey.get(to);
      if (a.group!=='Story'||b.group!=='Story') continue;
      const survivors=a.team.flatMap((m,i)=>m && !m.shadow ? [i] : []);
      const compact=survivors.length===b.team.filter(Boolean).length;
      const slots=survivors.map((i,idx)=>[i,compact?idx:i]);
      for (const [i,j] of slots) {
        assert(!b.team[j]?.shadow && b.team[j]?.species===a.team[i].species,'Unexpected rematch '+to);
      }
      if (pairs.has(to)) assert.equal(pairs.get(to).from,from);
      pairs.set(to,{from,slots});
    }
  return pairs;
}

function partnersFor(game,t) {
  const list=chapters[game][t.key];
  if (!list) return null;
  const picks=new Map();
  for (let j=0;j<list.length;j+=2) picks.set(list[j]-1,list[j+1]);
  return picks;
}
module.exports={chapters,rematches,partnersFor};
