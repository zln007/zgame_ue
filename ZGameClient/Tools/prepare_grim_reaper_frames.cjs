// The GIFs have different framing. Register the belt and hood at the same
// scale in their ready pose, leaving the floating robe and blade free to move.
const prepare = require('./registered_gif.cjs');
const takes = {
  idle: {size:[388,466], pages:36, delayMs:50, anchor:[232,428], ppu:8.2, loop:true,
    ids:[0,3,6,9,12,15,18,21,24,27,30,33], times:Array(12).fill(150)},
  run: {size:[378,410], pages:36, delayMs:50, anchor:[225,396], ppu:8, loop:true,
    ids:[0,4,9,13,18,22,27,31], times:[200,250,200,250,200,250,200,250]},
  // Frame 9 is the first forward contact. Skip the clipped blade in 16
  // and the long hold with the weapon on the other side after the follow-through.
  attack: {size:[696,504], pages:36, anchor:[380,418], ppu:6.9, hit:7,
    ids:[0,2,3,4,6,8,9,10,11,12,13,14,15,17,18,19],
    times:[50,50,50,60,50,40,80,50,50,50,50,50,60,40,40,50]}
};

prepare({unit:'grim_reaper',name:'死神',takes,logicalFallback:true})
  .catch(e=>{console.error(e);process.exitCode=1});
