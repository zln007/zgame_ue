// Run before export_battle_137.cjs angel_v2. Rebuild directly from the four
// authored takes. Ordinary crops are also used by the UE troop list and fallback.
const fs = require('node:fs'), path = require('node:path');
const assert = require('node:assert/strict');
const {createHash} = require('node:crypto');
const {spawnSync,execFileSync} = require('node:child_process');
const sharp = require(require.resolve('sharp',{paths:[__dirname,path.join(__dirname,'card_art')]}));
const {battleRatio,cleanMatte} = require('./battle_sprite.cjs');
const {runDensity} = require('./run_sampling.cjs');
const project = path.resolve(__dirname,'..'), content = path.join(project,'Content/B');
const input = path.resolve(project,'../../../SrcTexture/character2/炽天使');
const dest = path.join(input,'animation_source_registered');
const unit = 'angel_v2', folder = path.join(project,'ArtSource/battleunits',unit);
const ffmpeg = process.env.FFMPEG || execFileSync('python3',['-c','import imageio_ffmpeg; print(imageio_ffmpeg.get_ffmpeg_exe())'],{encoding:'utf8'}).trim();
const sha = data=>createHash('sha256').update(data).digest('hex');
const json = p=>JSON.parse(fs.readFileSync(p));
const check = process.argv.includes('--check');
const W=1280,H=720,size=137,pivot=[68.5,90];
const skill='skill/skill1';
const pending=new Map();
function save(file,data) {
  const bytes=Buffer.isBuffer(data)?data:Buffer.from(JSON.stringify(data,null,2)+'\n');
  if(fs.existsSync(file) && bytes.equals(fs.readFileSync(file)))return;
  assert(!check,'Out of sync: '+file);
  pending.set(file,bytes);
}

// Each entry is [encoded frame (zero-based), guard x/y, tip x/y] before
// mirroring. The action, the HUD crop and the light ribbon share one transform.
const front={pivot:[657,680],pixelsPerUnit:12.5};
// The final pose has its own HD master. Keep the original recovery time,
// then let the renderer hold that pose while the soldier is inactive.
const ready={source:'seraph_ready_v1_source.png',pivot:[734,1060],pixelsPerUnit:19.4,
  width:1402,height:1122,padding:0};
const takes={
  idle:{...front,window:[0,96],ms:[87,88,87,88,87,88,87,88,87,87,87,87],poses:[
    [0,664,472,664,679],[8,664,476,664,683],[16,664,480,664,687],[24,664,479,664,686],
    [32,664,478,664,685],[40,664,475,664,682],[48,663,471,663,678],[56,663,475,663,682],
    [64,663,479,663,686],[72,664,479,663,686],[80,664,479,663,685],[88,664,476,664,682]]},
  // Both takes have a ~195 px halo. Share the body scale even with the wings folded.
  // Frame 79 bridges the fast upstroke. Skip the repeated downbeat at 88–89.
  // Allow room for the raised wing tips in the fallback crop only.
  run:{pivot:[661,760],pixelsPerUnit:front.pixelsPerUnit,windowShift:6,window:[72,89],flip:true,poses:[
    [72,635,574,361,586],[74,635,567,362,583],[76,634,562,361,574],[78,632,560,359,561],
    [79,631,561,359,559],[80,631,563,358,558],[83,631,570,358,564],[87,633,577,360,583]]},
  // Transition through the low guard into the grounded ready stance.
  attack:{...front,windowShift:9,poses:[
    [48,668,465,691,677],[49,698,442,813,640],[51,718,369,941,391],
    [52,738,217,909,-8],[53,678,122,667,-91],[55,630,97,502,-81],
    [57,586,121,407,94],[61,753,262,760,-46],[63,719,596,952,705],
    [68,714,588,947,705],[87,713,585,946,705],[49,698,442,813,640],[null,365,549,107,203]]},
  // The outstretched hand is held through the end of the movie. Use the
  // recorded transition in reverse to return to idle after the release.
  [skill]:{...front,poses:[
    [34,664,480,663,686],[39,654,485,656,690],[42,643,492,642,696],
    [45,618,509,610,713],[48,577,534,546,741],[51,534,553,464,747],
    [55,488,554,381,734],[62,470,542,316,695],[54,498,555,395,739],
    [49,561,544,522,747],[44,628,503,621,708],[38,658,483,657,689]]},
};

function decode(action,poses) {
  const source=action.split('/')[0]+'.mp4', file=path.join(input,source);
  const ids=[...new Set(poses.map(p=>p[0]).filter(Number.isInteger))].sort((a,b)=>a-b);
  const select=ids.map(i=>'eq(n\\,'+i+')').join('+');
  const result=spawnSync(ffmpeg,['-nostdin','-hide_banner','-i',file,'-vf','showinfo,select='+select,
    '-fps_mode','passthrough','-pix_fmt','rgb24','-f','rawvideo','-'],{maxBuffer:96<<20});
  if(result.error)throw result.error;
  const log=result.stderr.toString();
  assert.equal(result.status,0,log.slice(-500));
  const pts=Array.from(log.matchAll(/\bpts_time:\s*([\d.]+)/g),m=>Math.round(Number(m[1])*1000));
  const stride=W*H*3;
  assert.equal(pts.length,97,source);
  assert.equal(result.stdout.length,ids.length*stride,source);
  const frame=n=>result.stdout.subarray(ids.indexOf(n)*stride,(ids.indexOf(n)+1)*stride);
  return {source,sha256:sha(fs.readFileSync(file)),pts,frame};
}

// Extend only where the movie gate cuts through the tip. The cross section
// comes from the exposed edge of that very frame. Follow the two outer ink
// lines to the measured point and keep the dark contour around the bevel.
const gates={
  attack:{52:[882,908],53:[641,705],55:[524,600],61:[723,795]},
  [skill]:{48:[533,565],49:[511,550],51:[469,516],54:[398,432],55:[383,409]},
};
const pad=112;
function plate(frame,action,[n,gx,gy,tx,ty]){
  const rgb=Buffer.alloc(W*(H+pad*2)*3,255);
  frame.copy(rgb,pad*W*3);
  const gate=gates[action]?.[n];
  if(!gate)return rgb;
  const [l,r]=gate, y0=ty<0?0:H-1, dy=Math.sign(ty-y0);
  const length=Math.abs(ty-y0), bevel=Math.min(length,Math.round((r-l)*.86));
  const cx=(l+r)*.5, slope=(cx-gx)/(y0-gy), tilt=(tx-cx)/length;
  for(let k=1;k<=length;k++){
    const v=Math.max(0,1-(length-k)/bevel);
    const center=length>65?cx+tilt*k:(cx+k*dy*slope)*(1-v)+tx*v;
    const radius=(r-l)*.5;
    for(let x=Math.round(center-radius);x<=Math.round(center+radius);x++){
      // Measure the bevel along the raised blade, including its inclination.
      const along=(length-k+(tx-x)*tilt)/Math.hypot(1,tilt);
      const taper=length>65?Math.min(1,along/46):1-v;
      const dx=x-center;
      const margin=radius*taper-Math.abs(dx);
      if(margin<-.5)continue;
      const i=3*(y0*W+Math.round(cx+dx)), p=3*((y0+dy*k+pad)*W+x);
      if(margin<Math.min(5,radius*.32))rgb.fill(20,p,p+3);
      else if(taper<.76 && Math.abs(dx)<radius*.4)rgb.set([202,191,187],p);
      else rgb.set(frame.subarray(i,i+3),p);
    }
  }
  return rgb;
}

// The white armour, eyes and feathers are enclosed by ink. Flood the outside,
// gaps between wings and centre of the halo. The grey floor shadow is not art.
function key(rgb,action,n){
  const N=rgb.length/3, seen=new Uint8Array(N),outside=new Uint8Array(N);
  const queue=new Int32Array(N),steps=[-1,1,W,-W],idle=action==='idle',run=action==='run';
  const halo=(x,y)=>idle && x>500 && x<766 && y>2 && y<154;
  for(let p=0;p<N;p++){
    const k=p*3,x=p%W,y=Math.floor(p/W)-pad;
    const ring=halo(x,y)||(run && x>407 && x<625 && y>131 && y<269);
    // A break in the right cape outline on contact would flood its ivory trim.
    const cape=action==='attack' && n===63 && x>812 && x<875 && y>383 && y<404;
    const extension=(y<0 || y>=H) && rgb[k+1]<253;
    seen[p]=+(extension || rgb[k+1]<(cape?222:97) || (ring && rgb[k]-rgb[k+2]>111));
  }
  for(let p=0;p<N;p++){
    if(seen[p])continue;
    let end=1,white=0,shadow=0,center=false;
    queue[0]=p;seen[p]=1;
    for(let j=0;j<end;j++){
      const a=queue[j],i=3*a;
      if(idle && a===(pad+75)*W+635)center=true;
      if(Math.min(rgb[i],rgb[i+1],rgb[i+2])>=245)white++;
      if(a>(pad+644)*W && rgb[i+1]>105 && rgb[i+1]<196 && Math.abs(rgb[i]-rgb[i+2])<21)shadow++;
      for(const step of steps){
        const b=a+step;
        if(b>=0 && b<N && !seen[b]){seen[b]=1;queue[end++]=b;}
      }
    }
    if(!p || center || (end>75 && white>.43*end) || (end>90 && shadow>40 && shadow+white>.76*end))
      for(let j=0;j<end;j++)outside[queue[j]]=1;
  }
  const data=Buffer.alloc(N*4);
  for(let p=W;p<N-W;p++){
    const x=p%W,y=Math.floor(p/W)-pad,k=3*p,i=4*p;
    if(x<175||x>1120)continue;
    if(!outside[p]){
      data[i]=rgb[k];data[i+1]=rgb[k+1];data[i+2]=rgb[k+2];data[i+3]=255;
    }else if(halo(x,y) && rgb[k]-rgb[k+2]>8){
      const a=Math.min(1,(rgb[k]-rgb[k+2]-8)/165);
      data[i]=255;data[i+1]=182;data[i+2]=29;data[i+3]=Math.round(255*a**1.38);
    }else if(rgb[k+1]<243){
      // Subpixel outline coverage against white or the baked shadow.
      for(const delta of steps){
        const q=p+delta;
        if(outside[q])continue;
        const ink=3*q,bg=Math.max(rgb[3*(p-delta)+1],rgb[k+1]);
        const a=(bg-rgb[k+1])/Math.max(1,bg-rgb[ink+1]);
        if(a>.04 && a<=1){
          data[i]=rgb[ink];data[i+1]=rgb[ink+1];data[i+2]=rgb[ink+2];data[i+3]=Math.round(255*a);
        }
        break;
      }
    }
  }
  return data;
}

async function sample(data,spec,raster,hd=raster!==size){
  const {width=W,height=H,padding=pad}=spec;
  const side=Math.round(size*spec.pixelsPerUnit*(hd?1:battleRatio));
  const left=Math.round((hd?68.5:spec.flip?69:68)*side/size-spec.pivot[0]);
  const top=Math.round((90+(hd?0:spec.windowShift||0))*side/size-spec.pivot[1]-padding);
  const raw={width:raster,height:raster,channels:4};
  const base=Buffer.alloc(side*side*4);
  for(let j=0;j<height+2*padding;j++){
    const x0=Math.max(-left,0), x1=Math.min(width,side-left);
    if(j+top>=0 && j+top<side)data.copy(base,4*((j+top)*side+left+x0),4*(j*width+x0),4*(j*width+x1));
  }
  const image=sharp(base,{raw:{width:side,height:side,channels:4}}).resize(raster,raster,{kernel:'lanczos3'});
  if(spec.flip)image.flop();
  const out=await image.raw().toBuffer();
  for(let i=3;i<out.length;i+=4){
    if(out[i]>0 && out[i]<=8 && Math.max(out[i-4],out[i+4],out[i-raster*4],out[i+raster*4])<=8)out[i]=0;
    if(!out[i]){out.fill(0,i-3,i);continue;}
    // Unpremultiplication can amplify codec chroma noise on near-clear ink.
    // The approved palette contains no green. Leave coverage untouched.
    const rb=Math.max(out[i-3],out[i-1]);
    if(out[i]<128 && out[i-2]>rb+12)out[i-2]=rb;
  }
  if(!hd)cleanMatte(out,raster);
  let l=raster,t=raster,r=0,b=0,soft=0;
  for(let p=0;p<raster*raster;p++){
    const a=out[4*p+3];
    if(!a)continue;
    const x=p%raster,y=Math.floor(p/raster);
    l=Math.min(x,l);t=Math.min(y,t);r=Math.max(x+1,r);b=Math.max(y+1,b);
    if(a<255)soft++;
  }
  assert(soft>100 && Math.min(l,t,raster-r,raster-b)>1,'Clipped or empty pose '+[l,t,r,b,raster]);
  const png=()=>sharp(out,{raw}).png({compressionLevel:9});
  return {full:await png().toBuffer(),box:[l,t,r,b],crop:hd?null:await png().extract({left:l,top:t,width:r-l,height:b-t}).toBuffer()};
}

async function main(){
  const source=fs.readFileSync(path.join(input,ready.source));
  const {data:poseData,info}=await sharp(source).raw().toBuffer({resolveWithObject:true});
  assert.deepEqual([info.width,info.height,info.channels],[ready.width,ready.height,4]);
  save(path.join(input,'seraph_ready_v1.png'),(await sample(poseData,ready,size,true)).full);
  const master={unit,pivot,actions:{},skillActions:{}};
  const manifest=json(path.join(folder,'animation.json'));
  const spells=json(path.join(folder,skill,'animation.json'));
  const ribbon=path.join(content,'fx/holy_sword/manifest.json'),fx=json(ribbon);
  assert.equal(fx.unitDirectory,unit);
  const landscape=path.join(content,'config/Landscape.json'),config=json(landscape);
  const form=config.units.find(u=>u.dir==='angel').advPortrait;
  assert.equal(form.dir,unit);
  assert.equal(manifest.actions.attack.hitTimeMs,form.impactMs);
  assert.equal(spells.clip.releaseTimeMs,config.units.find(u=>u.dir==='angel').advStats.angel.releaseTicks*100);
  for(const [action,spec] of Object.entries(takes)){
    const clip=action===skill?spells.clip:manifest.actions[action];
    const shift=spec.windowShift||0, origin=[-30,-14-shift];
    const {poses,flip=false}=spec, hdSide=action==='run'?size*runDensity:Math.round(size*2.5);
    if(spec.ms){
      clip.frameCount=poses.length;
      clip.frames=poses.map((_,i)=>(i+1)+'.png');
      clip.durationMs=spec.ms;
      form.clips[action]=spec.ms;
    }else{
      assert.equal(clip.frameCount,poses.length);
      assert.deepEqual(clip.durationMs,action===skill?form.skillClips.find(c=>c.action===action).durationMs:form.clips[action]);
    }
    const movie=decode(action,poses);
    const track={source:movie.source,sha256:movie.sha256,sourceSize:[W,H],sourceFps:24.15,
      sourceFrameCount:movie.pts.length,loop:clip.loop,window0:spec.window,flipped:flip,pivot:spec.pivot,
      pixelsPerUnit:spec.pixelsPerUnit,sourceCanvas:[size,size],canvasOrigin:origin,hdSide,regSubdir:action,frames:[]};
    (action===skill?master.skillActions:master.actions)[action]=track;
    for(const ev of ['hit','release']){
      const index=clip[ev+'Frame']-1;
      if(index>=0){
        const at=clip.durationMs.slice(0,index).reduce((a,b)=>a+b,0);
        assert.equal(at,clip[ev+'TimeMs']);
        track[ev+'Frame']=index+1;track[ev+'TimeMs']=at;track[ev+'SourceFrame0']=poses[index][0];
      }
    }
    const anchors=fx.anchors[action]={sourceCanvas:track.sourceCanvas,canvasOrigin:origin,frames:[]};
    const boxes=[];
    for(const [i,pose] of poses.entries()){
      const [n,gx,gy,tx,ty]=pose,name=(i+1)+'.png';
      const frameSpec=n===null?{...ready,windowShift:shift}:spec;
      const map=(x,y)=>[68+(x-frameSpec.pivot[0])*(flip?-1:1)/(frameSpec.pixelsPerUnit*battleRatio),
        90+shift+(y-frameSpec.pivot[1])/(frameSpec.pixelsPerUnit*battleRatio)].map(n=>Number(n.toFixed(2)));
      const rgba=n===null?poseData:key(plate(movie.frame(n),action,pose),action,n);
      const regular=await sample(rgba,frameSpec,size), hd=await sample(rgba,frameSpec,hdSide);
      save(path.join(dest,action,name),regular.full);
      save(path.join(dest,'hd',action,name),hd.full);
      save(path.join(folder,action,name),regular.crop);
      boxes.push(regular.box);
      anchors.frames.push({guard:map(gx,gy),tip:map(tx,ty)});
      const provenance=n===null?{source:ready.source,sourceSha256:sha(source),sourceSize:[ready.width,ready.height],
        pivot:ready.pivot,pixelsPerUnit:ready.pixelsPerUnit}:{sourceFrame0:n,sourceTimeMs:movie.pts[n]};
      track.frames.push({...provenance,durationMs:clip.durationMs[i],
        tipExtended:gates[action]?.[n]?true:undefined,sha256:sha(regular.full),hdSha256:sha(hd.full)});
    }
    const [l,t,r,b]=[0,1,2,3].map(k=>(k<2?Math.min:Math.max)(...boxes.map(box=>box[k])));
    const spriteOffset=[(l+r)/2-68,52+shift-(t+b)/2];
    Object.assign(clip,{sourceCanvas:track.sourceCanvas,canvasOrigin:origin,frameCropBoxes:boxes,cropBox:[l,t,r,b],
      textureSize:[r-l,b-t],spriteOffset});
    delete clip.holySwordMask; // UE ribbons are placed from the two sockets, not the previous masks.
    if(action===skill)form.skillClips.find(c=>c.action===action).spriteOffset=spriteOffset;
    else form.offsets[['idle','run','attack'].indexOf(action)]=spriteOffset;
    console.log(action,clip.frameCount,'frames',clip.durationMs.reduce((a,b)=>a+b,0),'ms',hdSide);
  }
  save(path.join(dest,'source.json'),master);
  save(path.join(folder,'animation.json'),manifest);
  save(path.join(folder,skill,'animation.json'),spells);
  save(ribbon,fx);
  for(const [file,bytes] of pending){
    fs.mkdirSync(path.dirname(file),{recursive:true});
    fs.writeFileSync(file,bytes);
  }
  // Same layout measurement as Tools/export.cjs, only for this form.
  const python = process.env.ZGAME_PYTHON || (process.platform === 'win32' ? 'python' : 'python3');
  [form.idleLayout]=JSON.parse(execFileSync(python,[path.join(__dirname,'idle_layout.py')],
    {input:JSON.stringify([[unit,form.clips.idle.length]])}));
  save(landscape,config);
  if(pending.has(landscape))fs.writeFileSync(landscape,pending.get(landscape));
}
main().catch(e=>{console.error(e);process.exitCode=1});
