// Transparent GIF masters -> registered source plates + UE fallback clips.
// Rebuild the career table before exporting the trimmed frames137 atlas.
const fs = require('node:fs'), path = require('node:path'), assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const sharp = require(require.resolve('sharp', {paths:[__dirname,path.join(__dirname,'card_art')]}));
const {battleRatio,cleanMatte} = require('./battle_sprite.cjs');
const {runDensity} = require('./run_sampling.cjs');

module.exports = async function prepare({unit,name,takes,skill,retouch,logicalFallback=false}) {
  const project=path.resolve(__dirname,'..'), input=path.resolve(project,'../../../SrcTexture/character2',name);
  const dest = path.join(input,'animation_source_registered'), game=path.join(project,'Content/B/battleunits',unit);
  const side=137, pivot=[68.5,90], fallback=logicalFallback?pivot:[68,123];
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

  async function sample(take,frame,n,raster,regular) {
    const [w,h]=take.size, [cx,cy]=regular?fallback:pivot;
    const width=Math.round(side*take.ppu*(regular&&!logicalFallback?battleRatio:1));
    const x=Math.round(cx*width/side-take.anchor[0]), y=Math.round(cy*width/side-take.anchor[1]);
    const plate=Buffer.alloc(width*width*4),data=frame(n);
    assert(x>=0 && y>15 && x+w<=width);
    if(y+h>width)assert(!data.subarray((width-y)*w*4).some((v,i)=>i%4===3 && v));
    for(let j=0;j<Math.min(h,width-y);j++)data.copy(plate,4*((y+j)*width+x),4*j*w,4*(j+1)*w);
    retouch?.({take,n,plate,width,x,y,frame,w});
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

  const master={unit,pivot,actions:{},skillActions:{}};
  const manifest={schemaVersion:1,unitDirectory:unit,logicalCanvas:[76,76],actions:{}};
  for(const [action,take] of Object.entries(takes)){
    const source=action.split('/')[0]+'.gif', bytes=fs.readFileSync(path.join(input,source));
    const gif=sharp(bytes,{animated:true});
    const {width:w,pageHeight:h,pages,delay,hasAlpha}=await gif.metadata();
    assert.deepEqual([w,h,pages,hasAlpha],[...take.size,take.pages??30,true],source);
    assert(delay.every(ms=>ms===(take.delayMs??70)),source);
    const pixels=await gif.ensureAlpha().raw().toBuffer(),stride=w*h*4;
    const frame=n=>pixels.subarray(n*stride,(n+1)*stride);
    const {ids,times}=take,hdSide=Math.round(side*(action==='run'?runDensity:2.5));
    assert.equal(ids.length,times.length);
    assert(ids.every(n=>Number.isInteger(n) && n>=0 && n<pages));
    const track={source,sha256:sha(bytes),sourceSize:take.size,sourceFrameCount:pages,loop:!!take.loop,
      flipped:false,pivot:take.anchor,pixelsPerUnit:take.ppu,hdSide,frames:[]};
    (action===skill?master.skillActions:master.actions)[action]=track;
    const clip={frameCount:ids.length,durationMs:times,loop:track.loop,sourceCanvas:[side,side],
      canvasOrigin:[38-fallback[0],76-fallback[1]],frameCropBoxes:[]};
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
    clip.spriteOffset=[(l+r)/2-fallback[0],fallback[1]-38-(t+b)/2];
    if(action!==skill)manifest.actions[action]=clip;
    else if(!sourceOnly)put(path.join(game,action,'animation.json'),json({unitDirectory:unit,action,clip}));
    console.log(unit,action,ids.length,'frames',sum(times),'ms',clip.hitTimeMs||clip.releaseTimeMs||'loop');
  }
  put(path.join(dest,'source.json'),json(master));
  if(!sourceOnly)put(path.join(game,'animation.json'),json(manifest));
  for(const [file,bytes] of pending){
    fs.mkdirSync(path.dirname(file),{recursive:true});fs.writeFileSync(file,bytes);
  }
};
