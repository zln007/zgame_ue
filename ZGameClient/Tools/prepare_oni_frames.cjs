// Master GIF indices start at zero. Use one boot line and one scale per take.
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const sharp = require(require.resolve('sharp',{paths:[__dirname,path.join(__dirname,'card_art')]}));
const prepare = require('./registered_gif.cjs');
const skill = 'skill/skill5';
const takes = {
  idle: {size:[388,522], anchor:[187,501], ppu:10.76, loop:true,
    ids:[0,2,4,6,8,10,12,14,16,18,20,22,24,26,28], times:Array(15).fill(140)},
  run: {size:[442,454], anchor:[221,450], ppu:9.82, loop:true,
    ids:[12,14,16,17,18,20,22,23], times:[140,140,70,70,140,140,70,70]},
  // One downswing. Preserve the existing 189 ms contact and 600 ms recovery.
  attack: {size:[554,436], pages:36, anchor:[281,368], ppu:6.82, hit:7,
    ids:[11,14,16,17,18,19,20,21,22,24,26,29,32,35],
    times:[35,32,31,30,30,31,48,46,45,46,51,55,58,62]},
  [skill]: {size:[378,432], delayMs:90, anchor:[184,405], ppu:8.25, release:7,
    ids:[0,5,8,9,10,11,12,15,20,25,27,29],
    times:[40,40,40,40,40,40,60,60,60,60,60,60]}
};

// At contact only, the pink fan ends on the dark spine of the katana.
// Stop on the first metal pixel in each column, preserving the silver edge below.
function separateFan({take,n,plate,width,x,y}) {
  if (take !== takes.attack || n !== 20) return;
  let removed=0;
  for (let col=367;col<=549;col++) {
    // The right horn reaches x=379. At its height the fan starts beyond x=410.
    for (let row=col<390?225:44;row<=304;row++) {
      const p=4*((y+row)*width+x+col);
      if (!plate[p+3]) continue;
      // Isolated dark GIF dither above the spine is part of the fan too.
      if (row>=286 && plate[p]<205) break;
      plate.fill(0,p,p+4);
      removed++;
    }
  }
  assert(removed>22000 && removed<38000, 'Inspect the new contact blade before exporting');
}

// Sample the same parabola as FOniPaint::Blade on the final cropped texture.
// Run after export_battle_137, since a changed crop can displace all three sockets.
async function checkBlades(unit, clips) {
  const root=path.resolve(__dirname,'../Content/B/battleunits',unit);
  const read=f=>JSON.parse(fs.readFileSync(path.join(root,f),'utf8'));
  const sockets=read('effect/yomi.json'), {actions}=read('frames137/animation.json');
  for (const [action,take] of Object.entries(clips)) {
    const clip=actions[action];
    assert.deepEqual(clip.durationMs,take.times);
    assert.equal(sockets[action].length,take.ids.length);
    for (const [i,points] of sockets[action].entries()) {
      const file=path.join(root,'frames137',action,(i+1)+'.png');
      const {data,info:{width,height}}=await sharp(file).ensureAlpha().raw().toBuffer({resolveWithObject:true});
      assert.equal(points.length,6);
      for (let j=0;j<=100;j++) {
        const t=j/100;
        const sample=k=>Math.floor(points[k]*(1-t)+points[k+4]*t+
          (points[k+2]-(points[k]+points[k+4])/2)*4*t*(1-t));
        const x=sample(0),y=sample(1);
        assert(x>=0 && y>=0 && x<width && y<height && data[(y*width+x)*4+3]>=64,
          'Detached socket: '+file+' at '+j+'%');
      }
      if (i+1!==clip.hitFrame)continue;
      if (unit==='oni_samurai_v2') {
        // The sweep must reach the point and continue above it, in the correct colour.
        const [x,y]=points.slice(4);
        for(const dy of [0,-6]){
          const p=4*((y+dy)*width+x);
          const [r,g,b,a]=data.subarray(p,p+4);
          assert(a>200 && r>205 && b>215 && (action==='attack'?g<240:g>240),
            'Incorrect edge coverage: '+file);
        }
      } else {
        // The fan above the blade is empty. Leave the helmet horn on the other side intact.
        for (let y=5;y<79;y++) for (let x=91;x<width;x++)
          assert.equal(data[(y*width+x)*4+3],0,'Baked fan on contact frame');
        assert(data[4*(16*width+80)+3]>128,'Missing right horn');
      }
    }
  }
}

async function main() {
  await prepare({unit:'oni_samurai',name:'鬼武者',takes,skill,retouch:separateFan});
  if (process.argv.includes('--check') && !process.argv.includes('--source-only')) await checkBlades('oni_samurai',takes);
}
module.exports={checkBlades};
if(require.main===module)main().catch(e=>{console.error(e);process.exitCode=1});
