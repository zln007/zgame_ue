// Idle and run use the existing decay rig. The attack has a separate video take.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const {execFileSync}=require('node:child_process');
const sharp=require('sharp'),assert=require('node:assert/strict'),rig=require('./decay_rig.cjs');
const project=path.resolve(__dirname,'../..');
const base=project+'/ArtSource/battleunits/zombie_v2';
const ue=base+'/decay',review=project+'/Saved/Review/ZombieKing';
const read=file=>JSON.parse(fs.readFileSync(file));
const source=read(base+'/animation.json').actions;
const manifest=read(ue+'/animation.json');
const hash=x=>crypto.createHash('sha256').update(x).digest('hex');
function publish(file,bytes){
  const dst=path.join(ue,file);
  if(!fs.existsSync(dst)||!fs.readFileSync(dst).equals(Buffer.from(bytes)))fs.writeFileSync(dst,bytes);
}
const json=o=>JSON.stringify(o,null,2)+'\n';
const raw=(data,width,height)=>sharp(data,{raw:{width,height,channels:4}});
function bounds(data,w,h){
  let l=w,t=h,r=0,b=0;
  for(let i=0;i<w*h;i++)if(data[i*4+3]>18){
    const x=i%w,y=Math.floor(i/w);
    l=Math.min(l,x);r=Math.max(r,x+1);t=Math.min(t,y);b=Math.max(b,y+1);
  }
  assert(l>=2&&r<w-2&&t>=2&&b<h-2&&r>l&&b>t,'Truncated or empty frame');
  return [l,t,r,b];
}
const svg=(w,h,s)=>Buffer.from('<svg xmlns="http://www.w3.org/2000/svg" width="'+w+'" height="'+h+'">'+s+'</svg>');
// The ground and contact shadows belong to the preview
// stage. The transparent actor sprites carry no scenery, text, trails or FX.
function stage(action,w,h,origin,ms){
  const [x,y]=origin;
  let s='<rect width="100%" height="100%" fill="#302e40"/><path fill="#272533" d="M0 '+(y-14)+'h'+w+'v70H0Z"/>';
  const shift=action==='run'?ms*180/1501:0;
  for(let i=-1;i<13;i++)s+='<path d="M'+(i*60-shift)+' '+(y+10)+'l19 -2 9 3 -16 1Z" fill="#43404d"/>';
  for(let i=0;i<12;i++)s+='<ellipse cx="'+x+'" cy="'+(y-2)+'" rx="'+(118-5*i)+'" ry="'+(15-i*.8)+'" fill="#0e0b15" opacity=".085"/>';
  return svg(w,h,s);
}
async function pose(action,i,idleCount=6) {
  const {svg:frame,root:foot,origin}=rig.draw(action,i,idleCount);
  const {data,info:{width:w,height:h}}=await sharp(frame,{density:36}).ensureAlpha().raw().toBuffer({resolveWithObject:true});
  const [l,t,r,b]=bounds(data,w,h);
  const cx=(foot[0]-origin[0])/2,cy=(foot[1]-origin[1])/2;
  const unit={run:0.28,idle:0.35}[action];
  const side=Math.ceil(256/unit),left=Math.floor((l+r-side)/2),top=Math.floor((t+b-side)/2);
  const square=Buffer.alloc(side*side*4),a=Math.max(0,left),z=Math.min(w,left+side);
  assert(r-l<side&&b-t<side);
  for(let row=Math.max(0,top);row<Math.min(h,top+side);row++)
    data.copy(square,((row-top)*side+a-left)*4,(row*w+a)*4,(row*w+z)*4);
  const pixels=await raw(square,side,side).resize(256,256,{kernel:'lanczos3'}).raw().toBuffer();
  for(let p=3;p<pixels.length;p+=4)if(pixels[p]<14)pixels.fill(0,p-3,p+1);
  const box=bounds(pixels,256,256), frameBytes=await raw(pixels,256,256).png({compressionLevel:9}).toBuffer();
  const scale=256/side;
  const pivot=[(cx-left)*scale,(cy-top)*scale];
  const density=625*scale/manifest.logicalHeight;
  const preview=await raw(data,w,h).resize(540,426,{kernel:'lanczos3'}).png().toBuffer();
  return {frameBytes,box,pivot,density,preview};
}
async function exportClip(action) {
  const {durationMs,loop}=source[action];
  const count=durationMs.length;
  assert.equal(count,action==='run'?rig.steps.length:count);
  const frames=await Promise.all(durationMs.map((_,i)=>pose(action,i,count)));
  const settings=manifest.actions[action]={density:frames[0].density,durationMs,loop,frames:[]};
  const clip=[],sheet=[];
  let ms=0;
  const w=action==='run'?452:484,h=406,x=action==='run'?215:222,y=367;
  for (const [i,{frameBytes,box,pivot,preview}] of frames.entries()) {
    const name=action+'/'+(i+1)+'.png';
    publish(name,frameBytes);
    settings.frames.push({box,pivot});
    const actor=await sharp(preview).extract({left:242-x,top:372-y,width:w,height:h}).png().toBuffer();
    const pic=await sharp(stage(action,w,h,[x,y],ms)).composite([{input:actor}]).png().toBuffer();
    clip.push(pic);
    const col=i%4,row=Math.floor(i/4),cw=320,ch=284;
    sheet.push({input:await sharp(pic).resize(cw,ch-22,{fit:'contain',background:'#302e40'}).png().toBuffer(),left:col*cw,top:row*ch});
    sheet.push({input:svg(cw,22,'<rect width="100%" height="100%" fill="#181822"/><text x="12" y="16" fill="#dddae7" font-family="Arial" font-size="14">'+String(i+1).padStart(2,'0')+'   /   '+ms+' ms</text>'),left:col*cw,top:row*ch+ch-22});
    ms+=durationMs[i];
  }
  assert.equal(new Set(frames.map(f=>hash(f.frameBytes))).size,count);
  const delay=durationMs.map((d,i)=>{
    const before=durationMs.slice(0,i).reduce((a,b)=>a+b,0);
    return 10*(Math.round((before+d)/10)-Math.round(before/10));
  });
  const dir=review+'/'+action;
  fs.mkdirSync(dir,{recursive:true});
  await sharp(clip,{join:{animated:true}}).gif({loop:0,delay,keepDuplicateFrames:true,dither:0}).toFile(dir+'/loop.gif');
  await sharp({create:{width:1280,height:Math.ceil(count/4)*284,channels:3,background:'#181822'}}).composite(sheet).png().toFile(dir+'/frames.png');
  const gif=await sharp(dir+'/loop.gif',{animated:true}).metadata();
  assert.equal(gif.pages,count);
  console.log(action,count,ms+'ms','loop',frames.map(f=>f.box.join(',')).join(' '));
}
(async()=>{
  fs.mkdirSync(review,{recursive:true});
  const idleOnly=process.argv.includes('--idle-only');
  for(const key of (idleOnly?['idle']:['run','idle']))await exportClip(key);
  publish('animation.json',json(manifest));
  const options={cwd:project,stdio:'inherit'};
  if(!idleOnly){
    const py=process.env.ZGAME_PYTHON||'python3';
    execFileSync(py,['Tools/prepare_zombie_attack.py'],options);
  }
  execFileSync(process.execPath,['Tools/export_battle_137.cjs','zombie_v2/decay'],options);
})().catch(e=>{console.error(e);process.exitCode=1});

