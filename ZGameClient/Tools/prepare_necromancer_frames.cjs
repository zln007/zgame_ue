// Pass --lord for the promoted form. Run before exporting career and export_battle_137.cjs.
const fs=require('node:fs'), path=require('node:path'), assert=require('node:assert/strict');
const {execFileSync,spawnSync}=require('node:child_process');
const {createHash}=require('node:crypto');
const sharp=require(require.resolve('sharp',{paths:[__dirname,path.join(__dirname,'card_art')]}));
const {battleRatio,cleanMatte}=require('./battle_sprite.cjs');
const {runDensity}=require('./run_sampling.cjs');
const ffmpeg=require.main===module && (process.env.FFMPEG||execFileSync('python3',['-c','import imageio_ffmpeg; print(imageio_ffmpeg.get_ffmpeg_exe())'],{encoding:'utf8'}).trim());
const lord=process.argv.includes('--lord') ? require('./necromancer_lord.cjs') : null;
const project=path.resolve(__dirname,'..'), unit=lord?'necromancer_v2':'necromancer', skill='skill/skill1';
const input=path.resolve(project,'../../../SrcTexture/character2',lord?'死灵教主':'死灵法师');
const dest=path.join(input,'animation_source_registered');
const folder=path.join(project,'ArtSource/battleunits',unit);
const check=process.argv.includes('--check'), sourceOnly=process.argv.includes('--source-only');
const W=800,H=720,pad=114,side=137,pivot=[68.5,90],gateX=240;
const sha=b=>createHash('sha256').update(b).digest('hex');
const encode=v=>Buffer.from(JSON.stringify(v,null,2)+'\n');
const pending=new Map();
function put(file,bytes) {
  if(fs.existsSync(file)&&fs.readFileSync(file).equals(bytes))return;
  assert(!check,'Out of sync: '+file);
  pending.set(file,bytes);
}

// Positions below are in the centred 800px film gate. Use the boots and hood of
// the resting pose, never the size of the flame or the moving edge of the cape.
const takes=lord?.takes??{
  idle:{anchor:[421,672],ppu:14.4,window:[21,71],ids:[21,25,28,32,35,39,42,46,50,53,57,60,64,67]},
  run:{anchor:[401,660],ppu:14,window:[14,27],ids:[14,16,18,19,20,21,22,24]},
  attack:{anchor:[406,634],ppu:13.1,ids:[15,17,19,21,22,24,25,33,46,53,58,59,60,61,63,67],
    times:[40,40,40,40,35,35,45,45,60,60,40,35,35,40,50,60],release:9},
  [skill]:{anchor:[421,682],ppu:14.8,ids:[8,13,15,16,17,18,19,20,33,44,62,73,74,75,76,77,80,86],
    times:[80,75,65,60,55,55,55,55,65,60,60,45,40,40,40,40,50,60],release:9}
};

function decode(action,take){
  const source=action.split('/')[0]+(take.gifMs?'.gif':'.mp4'),file=path.join(input,source);
  const [w,h]=take.size??[W,H], gate=take.gifMs?0:gateX;
  const ids=[...new Set([...take.ids,...(!lord && action==='attack'?[49]:[])])].sort((a,b)=>a-b);
  const select=ids.map(i=>'eq(n\\,'+i+')').join('+');
  // Do not interpolate the 24.15 fps packets to the nominal 60 Hz time base.
  const out=spawnSync(ffmpeg,['-nostdin','-hide_banner','-i',file,'-vf',
    'showinfo,select='+select+',crop='+w+':'+h+':'+gate+':0',
    '-fps_mode','passthrough','-pix_fmt','rgb24','-f','rawvideo','-'],{maxBuffer:80<<20});
  if(out.error)throw out.error;
  const log=out.stderr.toString();
  assert.equal(out.status,0,log.slice(-500));
  const pts=[...log.matchAll(/\bpts_time:\s*([\d.]+)/g)].map(m=>Math.round(+m[1]*1000));
  assert.equal(pts.length,take.gifMs?30:97,source);
  if(take.gifMs)assert(pts.every((ms,i)=>ms===i*take.gifMs),source);
  const stride=w*h*3;
  assert.equal(out.stdout.length,stride*ids.length);
  const frame=n=>{const i=ids.indexOf(n);assert(i>=0);return out.stdout.subarray(i*stride,(i+1)*stride);};
  return {source,sha256:sha(fs.readFileSync(file)),pts,frame,gate,w,h};
}

// On the raised staff the crown leaves the picture. The return at 76 is intact.
// Offsets follow the two sockets of the skull, without translating the body.
const caps={17:[53,-19],18:[69,-61],19:[85,-87],20:[95,-99],33:[97,-96],
  44:[97,-95],62:[97,-95],73:[78,-80],74:[70,-71],75:[59,-55]};
function plate(movie,action,n){
  const frame=movie.frame(n), rgb=Buffer.alloc(W*(H+pad)*3);
  rgb.fill(frame.subarray(0,3),0,W*pad*3);
  frame.copy(rgb,W*pad*3);
  if(action===skill && caps[n]){
    const [dx,dy]=caps[n], donor=movie.frame(76);
    for(let y=0;y<114;y++)for(let x=96;x<283;x++){
      if(y>65 && x>261)continue; // keep the hood behind the staff
      const dst=((pad+y+dy)*W+x+dx)*3,src=(y*W+x)*3;
      const w=Math.min(1,(114-y)/13);
      for(let c=0;c<3;c++)rgb[dst+c]=Math.round(rgb[dst+c]*(1-w)+donor[src+c]*w);
    }
  }
  if(action==='attack')faceRight(rgb,movie,n);
  return rgb;
}

// The attack footage looks left but the book and staff are on the same
// side as idle. Reverse only the hood and the projecting sleeve. Use the
// exposed ribs from 21 and the first clean palm from 49 under the beam.
function inside(points,x,y){
  let hit=false;
  for(let i=0,j=points.length-1;i<points.length;j=i++){
    const [a,b]=points[i],[c,d]=points[j];
    if((b>y)!=(d>y)&&x<(c-a)*(y-b)/(d-b)+a)hit=!hit;
  }
  return hit;
}
const shifts={15:0,17:4,19:7,21:9,22:9,24:5,25:-7,33:-10,46:-10,53:-10,58:-9,59:-8,60:-7,61:-6,63:-5,67:-3};
const reach={25:934,33:955,46:979,53:977,58:956,59:938,60:920,61:897};
// The hand closes finger by finger. Trace the moving top edge instead of
// sliding a single outline down across the teeth and the shoulder plate.
const fingers={
  49:[[296,278],[319,275],[357,274],[376,295],[399,306],[428,318]],
  58:[[297,298],[311,292],[331,291],[345,287],[360,288],[374,302],[393,306],[406,316]],
  59:[[300,319],[314,310],[330,309],[341,303],[368,313],[388,321],[399,331],[411,325]],
  60:[[303,339],[310,327],[329,318],[348,316],[373,326],[388,336],[400,338],[412,332]],
  61:[[310,359],[322,339],[339,328],[367,331],[396,347],[411,343]]
};
const thumbs={
  49:[[350,366],[319,353],[303,355],[287,343],[296,332],[325,327],[325,309]],
  58:[[348,366],[323,361],[296,360],[301,349],[331,341],[328,321]],
  59:[[349,375],[328,370],[306,370],[310,358],[338,349],[336,337]],
  60:[[347,381],[332,377],[309,377],[314,368],[341,356],[338,342]],
  61:[[352,393],[335,400],[321,389],[328,374],[349,361],[346,356]]
};
function faceRight(rgb,movie,n){
  const dx=shifts[n],clean=movie.frame(15),body=movie.frame(21),rest=movie.frame(49);
  const hand=n===19?[[489,283],[505,257],[537,253],[572,272],[595,328],[509,331],[487,317],[519,302],[519,280]]:
    n===21||n===22?[[552,210],[650,210],[650,332],[574,309],[529,282],[535,263],[569,264]]:
    n===24?[[470,236],[502,238],[507,230],[551,247],[564,241],[574,332],[496,326],[453,288],[462,281],[489,286]]:[];
  if(reach[n]){
    for(let y=147;y<520;y++)for(let x=0;x<548;x++){
      if(x<275 || (x<315 && y>=390)){
        const j=(y*W+x)*3;
        if(n<=46)rest.copy(rgb,j+pad*W*3,j,j+3);
        continue;
      }
      if(y>=452)continue;
      if(y>400 && (x<314 || x>490))continue;
      const sx=x+9-dx;
      const a=(y*W+sx)*3,k=((pad+y)*W+x)*3;
      if(y<300 && sx>531){rgb.copy(rgb,k,0,3);continue;}
      body.copy(rgb,k,a,a+3);
    }
  }
  for(let y=53;y<356;y++)for(let x=261;x<599;x++){
    if(y>200&&inside(hand,x,y))continue;
    const sx=824+dx-x;
    if(y<190 && sx<262){rgb.copy(rgb,((pad+y)*W+x)*3,0,3);continue;}
    if(sx<262 || (y>230 && (sx<267 || sx>555 || y>355-Math.abs(sx-384)*.46)))continue;
    const a=(y*W+sx)*3,k=((pad+y)*W+x)*3;
    if(y>215 && clean[a+1]>174 && clean[a+1]-clean[a]>75 && x>475)continue;
    clean.copy(rgb,k,a,a+3);
  }
  if(!reach[n])return;
  const pose=n<58?49:n,arm=movie.frame(Math.max(49,n));
  const drop=({58:6,59:13,60:19,61:24})[pose]||0;
  const silhouette=[...fingers[pose],[478,318+drop],[510,332+drop],[499,359+drop],
    [467,377+drop],[451,400+drop],[380,431+drop],[357,403+drop],...thumbs[pose]];
  for(let y=270;y<466;y++)for(let x=280;x<510;x++){
    if(!inside(silhouette,x,y))continue;
    const k=((y+pad)*W+reach[n]-x)*3,a=(y*W+x)*3;
    arm.copy(rgb,k,a,a+3);
  }
}
const clamp=a=>Math.max(0,Math.min(1,a));
function key(rgb,action){
  const N=rgb.length/3,out=Buffer.alloc(N*4);
  const [R,G,B]=rgb.subarray(0,3);
  const steps=[1,-1,W,-W];
  const attack=action==='attack';
  for(let i=W;i<N-W;i++){
    const k=i*3,p=i*4,x=i%W,y=Math.floor(i/W)-pad;
    const r=rgb[k],g=rgb[k+1],b=rgb[k+2],excess=g-Math.max(r,b);
    const diff=Math.max(Math.abs(r-R),Math.abs(g-G),Math.abs(b-B));
    if(attack && x<340 && y>225 && excess>30 && g>120)continue;
    const fire=(x>75 && x<(action===skill?370:266) && y<284) ||
      (!attack && x>515 && y>105 && y<415) || (x>280 && x<540 && y>165 && y<295);
    if(diff<=12)continue;
    let alpha=1,red=r,green=g,blue=b;
    if(fire && (g>G+10 || (g>98 && diff>40 && r>R+20 && b>B+14))){
      // The raised flame is translucent green on green. Unmix from its
      // highlight, not its hue. The eyes inside the ink are opaque.
      const eye=x>285 && x<530 && y>174 && y<294;
      alpha=eye ? 1 : clamp((diff-13)/72);
      if(alpha<1 && alpha>0){
        red=R+(r-R)/alpha;green=G+(g-G)/alpha;blue=B+(b-B)/alpha;
      }
    }else if(excess>8 || diff<38){
      // Exclude the green-tinted floor shadow. At the ink boundary project
      // the colour onto the line from local backing to neighbouring ink.
      let q=-1;
      for(const step of steps){
        const j=k+step*3;
        if(rgb[j+1]<87 && rgb[j+1]-Math.max(rgb[j],rgb[j+2])<6 &&
           (q===-1 || rgb[j+1]<rgb[q+1]))q=j;
      }
      if(q<0)continue;
      const floor=y>600&&g<120;
      const bg=floor?[Math.round(R*.51),Math.round(G*.51),Math.round(B*.51)]:[R,G,B];
      const a=bg[0]-rgb[q],d=bg[1]-rgb[q+1],e=bg[2]-rgb[q+2];
      alpha=clamp(((bg[0]-r)*a+(bg[1]-g)*d+(bg[2]-b)*e)/Math.max(1,a*a+d*d+e*e));
      red=rgb[q];green=rgb[q+1];blue=rgb[q+2];
    }
    if(alpha<.04)continue;
    out[p]=Math.round(clamp(red/255)*255);out[p+1]=Math.round(clamp(green/255)*255);
    out[p+2]=Math.round(clamp(blue/255)*255);out[p+3]=Math.round(alpha*255);
  }
  // Green between two layers of dark ink belongs to the eyes and the skull.
  // Only restore enclosed regions that differ from the backing colour.
  const queue=new Int32Array(N), seen=new Uint8Array(N);
  for(let i=0;i<N;i++){
    if(seen[i]||out[4*i+3]>210)continue;
    let end=1,total=0;
    seen[i]=1;queue[0]=i;
    for(let k=0;k<end;k++){
      const a=queue[k],p=3*a;
      total+=Math.max(Math.abs(rgb[p]-R),Math.abs(rgb[p+1]-G),Math.abs(rgb[p+2]-B));
      for(const d of steps){
        const q=a+d;
        if(q<0||q>=N||seen[q]||out[4*q+3]>210)continue;
        seen[q]=1;queue[end++]=q;
      }
    }
    if(!i||total<end*20||i>W*(pad+280)||end>6000)continue;
    for(let j=0;j<end;j++){
      const p=queue[j];
      if(attack && p%W>230 && p%W<334)continue;
      if(Math.max(Math.abs(rgb[3*p]-R),Math.abs(rgb[3*p+1]-G),Math.abs(rgb[3*p+2]-B))<14)continue;
      rgb.copy(out,4*p,3*p,3*p+3);out[p*4+3]=255;
    }
  }
  return out;
}

async function sample(data,take,raster,fallback=false) {
  const [w,h]=take.size??[W,H],extra=lord?0:pad;
  const width=Math.round(side*take.ppu*(fallback?battleRatio:1));
  const cx=fallback?68:pivot[0],cy=pivot[1]+(fallback?(take.raiseWindow??0):0);
  const left=Math.round(cx*width/side-take.anchor[0]);
  const top=Math.round(cy*width/side-take.anchor[1]-extra);
  const image=Buffer.alloc(width*width*4);
  // Only the white backing / removed projectile may extend beyond the registration canvas.
  const first=Math.max(0,-left),end=Math.min(w,width-left);
  for(let y=0;y<h+extra;y++){
    if(y+top<0 || y+top>=width)continue;
    data.copy(image,4*((top+y)*width+left+first),4*(w*y+first),4*(w*y+end));
  }
  const pipeline=sharp(image,{raw:{width,height:width,channels:4}}).resize(raster,raster,{kernel:'lanczos3'});
  const rgba=await pipeline.raw().toBuffer();
  for(let i=3;i<rgba.length;i+=4){
    if(rgba[i]<=8 && Math.max(rgba[i-4],rgba[i+4],rgba[i-4*raster],rgba[i+4*raster])<=8)rgba[i]=0;
    if(!rgba[i])rgba.fill(0,i-3,i);
  }
  if(fallback)cleanMatte(rgba,raster);
  let l=raster,t=raster,r=0,b=0,soft=0;
  for(let i=0;i<raster*raster;i++){
    const a=rgba[i*4+3];if(!a)continue;
    const x=i%raster,y=Math.floor(i/raster);
    l=Math.min(x,l);t=Math.min(y,t);r=Math.max(x+1,r);b=Math.max(y+1,b);
    if(a<255)soft++;
  }
  assert(soft>70 && Math.min(l,t,raster-r,raster-b)>1,'Clipped or empty pose '+[l,t,r,b]);
  const png=sharp(rgba,{raw:{width:raster,height:raster,channels:4}}).png({compressionLevel:9});
  return {full:await png.toBuffer(),box:[l,t,r,b],
    crop:fallback?await png.extract({left:l,top:t,width:r-l,height:b-t}).toBuffer():undefined};
}

async function main(){
  const master={unit,pivot,actions:{},skillActions:{}};
  const manifest={schemaVersion:1,unitDirectory:unit,logicalCanvas:[76,76],actions:{}};
  for(const [action,take] of Object.entries(takes)){
    const movie=decode(action,take), count=take.ids.length, isSkill=action===skill;
    const hdSide=Math.round(side*(action==='run'?runDensity:2.5));
    const period=take.window && movie.pts[take.window[1]]-movie.pts[take.window[0]];
    const times=take.times||take.ids.map((_,i)=>Math.round((i+1)*period/count)-Math.round(i*period/count));
    const track={source:movie.source,sha256:movie.sha256,sourceSize:take.size??[1280,H],sourceFps:take.gifMs?1000/take.gifMs:24.15,
      sourceFrameCount:movie.pts.length,loop:!!take.window,window0:take.window,flipped:false,
      pivot:[movie.gate+take.anchor[0],take.anchor[1]],pixelsPerUnit:take.ppu,sourceCanvas:[side,side],
      hdSide,regSubdir:action,frames:[]};
    if(lord)Object.assign(track,take.metadata);
    else if(action==='attack'){
      track.projectileRemoval={range0:[25,48],cleanPose0:49};
      track.registration={hoodSource0:15,chestSource0:21,hoodShift:shifts,armAxisTwice:reach};
    }
    else if(isSkill)track.staffCrown={donor0:76,offsets:caps};
    (isSkill?master.skillActions:master.actions)[action]=track;
    const clip={frameCount:count,durationMs:times,loop:track.loop,sourceCanvas:[side,side],
      canvasOrigin:[-30,-14-(take.raiseWindow??0)],frameCropBoxes:[]};
    if(take.release){
      clip.releaseFrame=track.releaseFrame=take.release;
      clip.releaseTimeMs=track.releaseTimeMs=times.slice(0,take.release-1).reduce((a,b)=>a+b);
      track.releaseSourceFrame0=take.ids[take.release-1];
    }
    assert.equal(times.length,count);
    for(const [i,n] of take.ids.entries()){
      const name=(i+1)+'.png', data=lord?lord.key(movie,action,n):key(plate(movie,action,n),action);
      const regular=await sample(data,take,side,true),hd=await sample(data,take,hdSide);
      put(path.join(dest,action,name),regular.full);
      put(path.join(dest,'hd',action,name),hd.full);
      if(!sourceOnly)put(path.join(folder,action,name),regular.crop);
      clip.frameCropBoxes.push(regular.box);
      track.frames.push({sourceFrame0:n,sourceTimeMs:movie.pts[n],durationMs:times[i],
        sha256:sha(regular.full),hdSha256:sha(hd.full)});
    }
    const [l,t,r,b]=[0,1,2,3].map(k=>(k<2?Math.min:Math.max)(...clip.frameCropBoxes.map(box=>box[k])));
    clip.cropBox=[l,t,r,b];clip.spriteOffset=[(l+r)/2-68,52+(take.raiseWindow??0)-(t+b)/2];
    if(isSkill){
      if(!sourceOnly)put(path.join(folder,skill,'animation.json'),encode({unitDirectory:unit,action,clip}));
    }else manifest.actions[action]=clip;
    console.log(action,count,'frames',times.reduce((a,b)=>a+b),'ms',hdSide,clip.releaseTimeMs?'release '+clip.releaseTimeMs+' ms':'loop');
  }
  put(path.join(dest,'source.json'),encode(master));
  if(lord&&!sourceOnly)put(path.join(project,'Content/B/battleunits',unit,'effect/manifest.json'),encode(lord.sockets(battleRatio)));
  if(!sourceOnly)put(path.join(folder,'animation.json'),encode(manifest));
  for(const [file,bytes] of pending){
    fs.mkdirSync(path.dirname(file),{recursive:true});fs.writeFileSync(file,bytes);
  }
}
// Card art uses the same clean matte at source resolution, before either
// battlefield sampling pass. The two takes have different backing colours.
function idlePixels(rgb,advanced){
  assert.equal(rgb.length,W*H*3);
  const movie={w:W,h:H,frame:()=>rgb};
  if(advanced)return require('./necromancer_lord.cjs').key(movie,'idle');
  return key(plate(movie,'idle'),'idle').subarray(pad*W*4);
}
module.exports={idlePixels,idleGate:{left:gateX,top:0,width:W,height:H}};
if(require.main===module)main().catch(e=>{console.error(e);process.exitCode=1});
