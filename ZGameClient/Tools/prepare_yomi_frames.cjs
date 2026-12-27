// Source coordinates and indices are in the supplied transparent GIFs, starting at zero.
const assert = require('node:assert/strict');
const prepare = require('./registered_gif.cjs');
const {checkBlades} = require('./prepare_oni_frames.cjs');
const skill = 'skill/skill5';
const swing = [60,55,55,55,45,40,40,30,30,30,30,30,30,30,40];
const takes = {
  idle: {size:[438,434], anchor:[229,413], ppu:8.53, pages:36, delayMs:60, loop:true,
    ids:[0,2,4,6,8,10,12,14,16,18,20,22,24,26,28,30,32,34], times:Array(18).fill(120)},
  run: {size:[510,424], anchor:[280,416], ppu:8.57, pages:36, delayMs:60, loop:true,
    ids:[3,5,7,9,11,13,15,17], times:[120,120,120,130,120,120,120,130]},
  attack: {size:[784,504], anchor:[403,421], ppu:7.22, pages:36, delayMs:50, hit:7,
    ids:[0,2,4,6,7,8,9,10,12,14,16,21,28,31,34], times:swing},
  attack2: {size:[790,504], anchor:[410,411], ppu:7.04, pages:36, delayMs:70, hit:7,
    ids:[0,2,4,5,7,8,9,10,11,12,14,17,21,23,26], times:swing},
  [skill]: {size:[368,470], anchor:[204,404], ppu:7.13, pages:36, delayMs:50, release:7,
    ids:[0,3,6,9,12,15,18,21,24,27,30,34], times:[40,40,40,40,40,40,60,60,60,60,60,60]}
};

// Frame 7 crosses the top of the film gate. Continue the blade with the intact tip
// of frame 4, aligned to the width and tangent of the cut. Keep every in-gate pixel.
function restoreTip({frame,w,plate,width,x,y}) {
  const donor=frame(4), c=Math.SQRT1_2;
  for(let v=-70;v<0;v++) for(let u=-90;u<=22;u++) {
    const col=Math.round(193+(u+v)*c), row=Math.round(93+(v-u)*c);
    if(row<70 || row>116 || col>204)continue;
    const src=4*(row*w+col);
    if(donor[src+3])donor.copy(plate,4*((y+v)*width+x+293+u),src,src+4);
  }
}

// The trailing edge already touches the boots and the forward edge falls behind
// the point. Keep the trail rooted, shift the outer arc only. Replace the obscured
// strip of metal from the same pose after the flash clears, before compositing.
function retouch(ctx) {
  const {take,n,frame,plate,width,x,y,w}=ctx;
  if(!take.hit)return;
  const fire=take===takes.attack;
  if(fire && n===7)return restoreTip(ctx);
  const rise=fire && n===8;
  // [advance, lift, tip drop, first and last columns where the arc overlaps metal].
  // At the end of the sweep only sparks remain, already attached to the blade.
  const shift=fire ? {
    8:[54,32], 9:[64,0,12,620,740], 10:[64,0,16,583,739],
    12:[60,0,10,598,732], 14:[38,0,5,640,731]
  } : {
    9:[74,4,-3,575,730], 10:[74,4,2,574,730],
    11:[74,4,3,574,730], 12:[64,5,3,607,733]
  };
  if(!shift[n])return;
  const [advance,lift,tilt=0,from,to]=shift[n];
  const raw=frame(n), clear=frame(fire?21:19);
  const start=rise?542:556;
  const flare=Buffer.alloc(w*465*4);
  // The GIF has no separate FX plane. Cut along the curved leading edge instead
  // of carrying the exposed white point along when the arc moves.
  const front = v => fire ? to - Math.max(0,v-378)*.8 :
    n===12 ? to - Math.max(0,v-357)*1.4 : to - Math.max(0,v-341)*1.12;
  for(let u=start;u<w;u++) {
    // Trace the steel in the donor, excluding the last detached sparks.
    const drop=Math.round(tilt*(u-513)/257);
    let top=397, bottom=300;
    if(!rise) for(let j=300;j<397;j++) {
      if(!clear[4*(j*w+u)+3])continue;
      top=Math.min(top,j+drop);
      bottom=Math.max(bottom,j+drop);
    }
    for(let v=0;v<465;v++) {
      const dst=4*((v+y)*width+x+u);
      const p=4*(v*w+u);
      if(rise && v>=248-.35*(u-550)-.0022*(u-550)**2)continue;
      if(!rise && v>=top && v<=bottom) {
        const q=4*((v-drop)*w+u);
        clear.copy(plate,dst,q,q+4);
      } else plate.fill(0,dst,dst+4);
      if(!rise) {
        if(v>=(fire?360:345) && v<=(fire?407:378) && u>front(v))continue;
        if(u<from && v>=top-4 && v<=bottom+4)continue;
      }
      raw.copy(flare,p,p,p+4);
    }
  }
  // Inverse lookup avoids gaps between adjacent columns at the base of the arc.
  for(let u=start;u<w+advance;u++) {
    const d=Math.min(1,(u-start)/(advance+84));
    const col=u-Math.round(advance*d);
    for(let v=0;v<465;v++) {
      const p=4*(v*w+col);
      if(!flare[p+3])continue;
      const row=v-Math.round(lift*d);
      assert(x+u<width && y+row>=0);
      flare.copy(plate,4*((y+row)*width+x+u),p,p+4);
    }
  }
}

async function main() {
  const unit='oni_samurai_v2';
  await prepare({unit,name:'黄泉将军',takes,skill,retouch,logicalFallback:true});
  if(process.argv.includes('--check') && !process.argv.includes('--source-only'))await checkBlades(unit,takes);
}
main().catch(e=>{console.error(e);process.exitCode=1});
