// Transparent GIF masters -> registered source plates + UE fallback clips.
// Rebuild the career table before exporting the trimmed frames137 atlas.
const fs = require('node:fs'), path = require('node:path'), assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const sharp = require(require.resolve('sharp', {paths:[__dirname,path.join(__dirname,'card_art')]}));
const {battleRatio,cleanMatte} = require('./battle_sprite.cjs');
const {runDensity} = require('./run_sampling.cjs');
const commander = process.argv.includes('--commander');
const project = path.resolve(__dirname,'..'), unit=commander?'death_knight_v2':'death_knight', skill='skill/skill5';
const input = path.resolve(project,'../../../SrcTexture/character2',commander?'黑暗统领':'死亡骑士');
const dest = path.join(input,'animation_source_registered'), game=path.join(project,'ArtSource/battleunits',unit);
const side=137, pivot=[68.5,90], fallback=[68,123];
const check=process.argv.includes('--check'), sourceOnly=process.argv.includes('--source-only');
const sha=data=>createHash('sha256').update(data).digest('hex');
const json=data=>Buffer.from(JSON.stringify(data,null,2)+'\n');
const sum=times=>times.reduce((a,b)=>a+b,0);
const pending=new Map();
function put(file,bytes) {
  if(fs.existsSync(file) && fs.readFileSync(file).equals(bytes))return;
  assert(!check,'Out of sync: '+file);
  pending.set(file,bytes);
}

// Fixed saddle/hoof line per take. Keep the lunge, rear and canter intact.
// Measurements are in the original GIF, before sampling for either density.
const takes=commander ? {
  idle:{size:[422,408],anchor:[211,403],ppu:6.22,loop:true,
    ids:[0,2,4,6,8,10,12,14,16,18,20,22,24,26,28],times:Array(15).fill(140)},
  // Measure the steel soles, not the purple ground flame. Move only the
  // fallback window to fit the wide take. Frame 12 repeats the first pose.
  run:{size:[564,420],anchor:[291,416],ppu:6.22,loop:true,pages:36,delayMs:60,fallbackX:74,
    ids:[0,1,2,4,6,8,9,11],times:[80,60,70,100,80,100,120,90]},
  // Preserve the original 40 ms swing and first forward contact. Drop the idle tail.
  attack:{size:[460,504],anchor:[230,436],ppu:5.77,hit:6,
    ids:[0,1,2,3,4,5,6,7,9,11,12,13,14,15,16,17,18],
    times:[40,40,40,40,40,40,40,80,80,40,40,40,40,40,40,40,40]},
  [skill]:{size:[356,504],anchor:[178,436],ppu:5.77,release:13,
    ids:[0,2,3,4,5,6,7,8,9,10,11,12,13,16,20,21,22,23,24,25,26,27,29],
    times:[140,...Array(11).fill(70),90,100,90,...Array(7).fill(60),90]}
} : {
  idle:{size:[416,416],anchor:[208,406],ppu:6.22,loop:true,
    ids:[0,2,4,6,8,10,12,14,16,18,20,22,24,26,28],times:Array(15).fill(140)},
  // Preserve the 700 ms cue. Match frame centres to the planted hoof travel
  // (2..5 in front, 8..12 behind). Frame 14 repeats the contact at 2.
  run:{size:[442,388],anchor:[221,384],ppu:5.77,loop:true,pages:36,delayMs:50,
    ids:[2,3,4,5,7,8,10,12],times:[80,60,60,90,90,120,120,80]},
  attack:{size:[456,504],anchor:[228,437],ppu:5.77,hit:7,
    ids:Array.from({length:15},(_,i)=>i),times:Array(15).fill(60)},
  [skill]:{size:[358,494],anchor:[179,432],ppu:5.77,release:14,
    ids:[0,2,3,4,5,6,7,8,9,11,15,19,20,21,22,23,24,25,26,27,29],
    times:[80,60,60,60,60,60,60,60,60,90,120,100,70,70,55,55,55,55,55,65,90]}
};

// Continue the sword above the GIF only, matching blade width and centre line
// against an intact tip from the same take (zero-based frame numbers).
function tip(plate,width,x,y,donor,w,first=0) {
  function span(data,start) {
    let l=0;
    while(l<w && !data[4*(start+l)+3])l++;
    assert(l<w);
    let r=l+1;
    while(r<w && data[4*(start+r)+3])r++;
    return [l,r];
  }
  const [left,right]=span(plate,y*width+x);
  assert(left<130 && right-left<=14);
  const [l8,r8]=span(plate,(y+8)*width+x);
  const slope=commander?(l8+r8-left-right)/16:.21;
  for(let j=first;j<first+16;j++){
    const [l,r]=span(donor,j*w);
    if(r-l>=right-left) {
      for(let k=first;k<j;k++){
        const [a,b]=span(donor,k*w);
        const dx=Math.round((left+right-a-b)*.5-(j-k)*slope);
        donor.copy(plate,4*((y-j+k)*width+x+a+dx),4*(k*w+a),4*(k*w+b));
      }
      return;
    }
  }
  assert.fail('Missing sword tip');
}

async function sample(take,frame,n,raster,regular) {
  const [w,h]=take.size, [cx,cy]=regular?[take.fallbackX??fallback[0],fallback[1]]:pivot;
  const width=Math.round(side*take.ppu*(regular?battleRatio:1));
  const x=Math.round(cx*width/side-take.anchor[0]), y=Math.round(cy*width/side-take.anchor[1]);
  const plate=Buffer.alloc(width*width*4),data=frame(n);
  assert(x>=0 && y>15);
  const copyWidth=Math.min(w,width-x);
  if(y+h>width)assert(!data.subarray((width-y)*w*4).some((v,i)=>i%4===3 && v));
  for(let j=0;j<Math.min(h,width-y);j++){
    // The commander GIF has extra transparent columns on the right.
    if(copyWidth<w)assert(!data.subarray(4*(j*w+copyWidth),4*(j+1)*w).some((v,i)=>i%4===3 && v));
    data.copy(plate,4*((y+j)*width+x),4*j*w,4*(j*w+copyWidth));
  }
  if(!commander && take.hit && (n===3 || n===4))tip(plate,width,x,y,frame(5),w);
  if(commander && take.release && n>=10 && n<=22)tip(plate,width,x,y,frame(9),w,3);
  const raw=size=>({width:size,height:size,channels:4});
  const rgba=await sharp(plate,{raw:raw(width)}).resize(raster,raster,{kernel:'lanczos3'}).raw().toBuffer();
  if(regular)cleanMatte(rgba,raster);
  let l=raster,t=raster,r=0,b=0,soft=0;
  for(let i=0;i<raster*raster;i++){
    const a=rgba[4*i+3];
    if(!a){rgba.fill(0,4*i,4*i+3);continue;}
    const u=i%raster,v=Math.floor(i/raster);
    l=Math.min(l,u); t=Math.min(t,v); r=Math.max(r,u+1); b=Math.max(b,v+1);
    if(a<255)soft++;
  }
  assert(soft>100 && Math.min(l,t,raster-r,raster-b)>1,'Clipped pose '+[l,t,r,b]);
  const png=sharp(rgba,{raw:raw(raster)}).png({compressionLevel:9});
  return {full:await png.toBuffer(),box:[l,t,r,b],
    crop:regular?await png.extract({left:l,top:t,width:r-l,height:b-t}).toBuffer():undefined};
}
async function main() {
  const master={unit,pivot,actions:{},skillActions:{}};
  const manifest={schemaVersion:1,unitDirectory:unit,logicalCanvas:[76,76],actions:{}};
  for(const [action,take] of Object.entries(takes)){
    const source=action.split('/')[0]+'.gif', bytes=fs.readFileSync(path.join(input,source));
    const gif=sharp(bytes,{animated:true});
    const {width:w,pageHeight:h,pages,delay,hasAlpha}=await gif.metadata();
    assert.deepEqual([w,h,pages,hasAlpha],[...take.size,take.pages??30,true],source);
    assert(delay.every(ms=>ms===(take.delayMs??(take.hit?(commander?40:60):70))),source);
    const pixels=await gif.ensureAlpha().raw().toBuffer(),stride=w*h*4;
    const frame=n=>pixels.subarray(n*stride,(n+1)*stride);
    const {ids,times}=take,hdSide=Math.round(side*(action==='run'?runDensity:2.5));
    assert.equal(ids.length,times.length);
    const track={source,sha256:sha(bytes),sourceSize:take.size,sourceFrameCount:pages,loop:!!take.loop,
      flipped:false,pivot:take.anchor,pixelsPerUnit:take.ppu,hdSide,frames:[]};
    (action===skill?master.skillActions:master.actions)[action]=track;
    const footX=take.fallbackX??fallback[0];
    const clip={frameCount:ids.length,durationMs:times,loop:track.loop,sourceCanvas:[side,side],
      canvasOrigin:[38-footX,76-fallback[1]],frameCropBoxes:[]};
    for(const key of ['hit','release'])if(take[key]){
      clip[key+'Frame']=track[key+'Frame']=take[key];
      clip[key+'TimeMs']=track[key+'TimeMs']=sum(times.slice(0,take[key]-1));
    }
    for(const [i,n] of ids.entries()){
      const name=(i+1)+'.png';
      const regular=await sample(take,frame,n,side,true),hd=await sample(take,frame,n,hdSide,false);
      put(path.join(dest,action,name),regular.full);
      put(path.join(dest,'hd',action,name),hd.full);
      if(!sourceOnly)put(path.join(game,action,name),regular.crop);
      clip.frameCropBoxes.push(regular.box);
      track.frames.push({sourceFrame0:n,sourceTimeMs:sum(delay.slice(0,n)),durationMs:times[i],
        sha256:sha(regular.full),hdSha256:sha(hd.full)});
    }
    const [l,t,r,b]=[0,1,2,3].map(k=>(k<2?Math.min:Math.max)(...clip.frameCropBoxes.map(box=>box[k])));
    clip.cropBox=[l,t,r,b];
    clip.spriteOffset=[(l+r)/2-footX,fallback[1]-52-(t+b)/2];
    if(action!==skill)manifest.actions[action]=clip;
    else if(!sourceOnly)put(path.join(game,action,'animation.json'),json({unitDirectory:unit,action,clip}));
    console.log(action,ids.length,'frames',sum(times),'ms',clip.hitTimeMs||clip.releaseTimeMs||'loop');
  }
  put(path.join(dest,'source.json'),json(master));
  if(!sourceOnly)put(path.join(game,'animation.json'),json(manifest));
  for(const [file,bytes] of pending){
    fs.mkdirSync(path.dirname(file),{recursive:true});fs.writeFileSync(file,bytes);
  }
}
main().catch(e=>{console.error(e);process.exitCode=1});
