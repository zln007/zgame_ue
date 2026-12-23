// Register the mask at the same logical point in both GIFs. The pans and wisp move freely.
// Original frame 25 (zero-based 24) is the bright flash at full tilt.
const prepare = require('./registered_gif.cjs');
const skill = 'skill/skill5';
const takes = {
  idle: {size:[426,442], pages:36, delayMs:60, anchor:[214,411], ppu:8, loop:true,
    ids:[0,6,12,18,24,30], times:Array(6).fill(360)},
  [skill]: {size:[554,434], pages:36, delayMs:70, anchor:[278,415], ppu:8, release:25,
    ids:Array.from({length:36},(_,i)=>i), times:[...Array(22).fill(85),70,60,...Array(12).fill(70)]}
};
prepare({unit:'scales_arbiter',name:'天秤判官',takes,skill,logicalFallback:true})
  .catch(e=>{console.error(e);process.exitCode=1});
