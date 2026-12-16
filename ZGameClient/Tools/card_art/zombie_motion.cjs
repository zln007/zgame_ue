// Build the unarmed skin in its own directory. No changes to the legacy Cocos
// clips or the hit schedule. Use the original timing table for every export.
const fs=require('node:fs'),path=require('node:path'),crypto=require('node:crypto');
const sharp=require('sharp'),assert=require('node:assert/strict'),rig=require('./decay_rig.cjs');
const project=path.resolve(__dirname,'../..'),root=path.resolve(project,'../../..');
const base=root+'/assets/hotpatch_package/battleunit/zombie_v2';
const ue=project+'/Content/B/battleunits/zombie_v2/decay';
const out=base+'/decay',review=project+'/Saved/Review/ZombieKing';
const read=file=>JSON.parse(fs.readFileSync(file));
const source=read(base+'/animation.json').actions;
const manifest={version:1,unit:'zombie_v2',size:256,logicalHeight:96,actions:{}};
const hash=x=>crypto.createHash('sha256').update(x).digest('hex');
const save=(p,data)=>{fs.mkdirSync(path.dirname(p),{recursive:true});fs.writeFileSync(p,data)};
const json=o=>JSON.stringify(o,null,2)+'\n';
const raw=(data,width,height)=>sharp(data,{raw:{width,height,channels:4}});
const durations={};
function bounds(data,w,h){
  let l=w,t=h,r=0,b=0;
  for(let i=0;i<w*h;i++)if(data[i*4+3]>18){
    const x=i%w,y=Math.floor(i/w);
    l=Math.min(l,x);r=Math.max(r,x+1);t=Math.min(t,y);b=Math.max(b,y+1);
  }
  assert(l>=2&&r<w-2&&t>=2&&b<h-2&&r>l&&b>t,'Truncated or empty frame');
  return [l,t,r,b];
}
function uuid(name){
  const v=hash('ZCDS/decay/'+name);
  return [v.slice(0,8),v.slice(8,12),'5'+v.slice(13,16),'a'+v.slice(17,20),v.slice(20,32)].join('-');
}
function meta(name,type){
  const file=out+(name?'/'+name:'')+'.meta';
  if(fs.existsSync(file))return;
  const tmpl=read(base+'/'+({dir:'run',img:'run/1.png',json:'animation.json'})[type]+'.meta');
  const info=JSON.parse(JSON.stringify(tmpl).replaceAll(tmpl.uuid,uuid(name)));
  if(type==='img'){
    for(const sm of Object.values(info.subMetas))sm.displayName=path.basename(name,'.png');
    const f=info.subMetas.f9941.userData;
    Object.assign(f,{width:256,height:256,rawWidth:256,rawHeight:256});
    Object.assign(f.vertices,{rawPosition:[-128,-128,0,128,-128,0,-128,128,0,128,128,0],
      uv:[0,256,256,256,0,0,256,0],minPos:[-128,-128,0],maxPos:[128,128,0]});
  }
  save(file,json(info));
}
function publish(file,bytes){
  save(out+'/'+file,bytes); save(ue+'/'+file,bytes);
  meta(file,file.endsWith('.png')?'img':'json');
}
const svg=(w,h,s)=>Buffer.from('<svg xmlns="http://www.w3.org/2000/svg" width="'+w+'" height="'+h+'">'+s+'</svg>');
// The ground, contact shadows and short impact burst belong to the preview
// stage. The transparent actor sprites carry no scenery, text, trails or FX.
function stage(action,w,h,origin,ms){
  const [x,y]=origin;
  let s='<rect width="100%" height="100%" fill="#302e40"/><path fill="#272533" d="M0 '+(y-14)+'h'+w+'v70H0Z"/>';
  const shift=action==='run'?ms*180/1501:0;
  for(let i=-1;i<13;i++)s+='<path d="M'+(i*60-shift)+' '+(y+10)+'l19 -2 9 3 -16 1Z" fill="#43404d"/>';
  for(let i=0;i<12;i++)s+='<ellipse cx="'+x+'" cy="'+(y-2)+'" rx="'+(118-5*i)+'" ry="'+(15-i*.8)+'" fill="#0e0b15" opacity=".085"/>';
  const t=(ms-source.attack.hitTimeMs)/260;
  if(action==='attack'&&t>=0&&t<1){
    const cx=x+185;
    s+='<g opacity="'+(1-t)+'"><ellipse cx="'+cx+'" cy="'+y+'" rx="'+(34+76*t)+'" ry="'+(7+11*t)+'" fill="none" stroke="#ffd68b" stroke-width="'+(1+4*(1-t))+'"/>';
    for(let k=0;k<10;k++){
      const side=k%2?1:-1,dx=side*(24+t*(36+7*k)),dy=8+(12+4*k)*(1-(2*t-1)**2);
      s+='<circle cx="'+(cx+dx)+'" cy="'+(y-dy)+'" r="'+(k%3+2)+'" fill="#e3b777"/>';
    }
    s+='</g>';
  }
  return svg(w,h,s);
}
async function pose(action,i) {
  const {svg:frame,root:foot,origin}=rig.draw(action,i);
  const {data,info:{width:w,height:h}}=await sharp(frame,{density:36}).ensureAlpha().raw().toBuffer({resolveWithObject:true});
  const [l,t,r,b]=bounds(data,w,h);
  const cx=(foot[0]-origin[0])/2,cy=(foot[1]-origin[1])/2;
  const unit={run:0.28,attack:0.249,idle:0.35}[action];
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
  const {durationMs,loop,hitFrame,hitTimeMs}=source[action];
  const count=durationMs.length;
  assert.equal(count,action==='run'?rig.steps.length:action==='attack'?rig.slam.length:6);
  if(action==='attack')assert.equal(durationMs.slice(0,hitFrame-1).reduce((a,b)=>a+b,0),hitTimeMs);
  durations[action]=durationMs;
  const frames=await Promise.all(durationMs.map((_,i)=>pose(action,i)));
  const settings=manifest.actions[action]={density:frames[0].density,durationMs,loop,hitFrame,hitTimeMs,frames:[]};
  const clip=[],sheet=[],wrists=[];
  let ms=0;
  const w=action==='run'?452:484,h=406,x=action==='run'?215:222,y=367;
  meta(action,'dir');
  for (const [i,{frameBytes,box,pivot,preview}] of frames.entries()) {
    const name=action+'/'+(i+1)+'.png';
    if(action==='attack'&&i>=4&&i<=7){
      const {svg:art}=rig.draw('attack',i);
      const input=await sharp(art,{density:40}).extract({left:1035,top:680,width:358,height:390}).png().toBuffer();
      wrists.push({input,left:(i-4)*360,top:0});
    }
    publish(name,frameBytes);
    settings.frames.push({box,pivot});
    const actor=await sharp(preview).extract({left:242-x,top:372-y,width:w,height:h}).png().toBuffer();
    const pic=await sharp(stage(action,w,h,[x,y],ms)).composite([{input:actor}]).png().toBuffer();
    clip.push(pic);
    const col=i%4,row=Math.floor(i/4),cw=320,ch=284;
    sheet.push({input:await sharp(pic).resize(cw,ch-22,{fit:'contain',background:'#302e40'}).png().toBuffer(),left:col*cw,top:row*ch});
    sheet.push({input:svg(cw,22,'<rect width="100%" height="100%" fill="#181822"/><text x="12" y="16" fill="'+(i+1===hitFrame?'#ffb74d':'#dddae7')+'" font-family="Arial" font-size="14">'+String(i+1).padStart(2,'0')+'   /   '+ms+' ms'+(i+1===hitFrame?'   HIT':'')+'</text>'),left:col*cw,top:row*ch+ch-22});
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
  if(wrists.length){
    await sharp({create:{width:1438,height:390,channels:3,background:'#777482'}}).composite(wrists).png().toFile(dir+'/wrist-05-08.png');
    await sharp(clip,{join:{animated:true}}).gif({loop:0,delay:durationMs.map(v=>v*2),keepDuplicateFrames:true,dither:0}).toFile(dir+'/slow.gif');
  }
  const gif=await sharp(dir+'/loop.gif',{animated:true}).metadata();
  assert.equal(gif.pages,count);
  console.log(action,count,ms+'ms',hitFrame?'impact at '+hitTimeMs+'ms':'loop',frames.map(f=>f.box.join(',')).join(' '));
}
(async()=>{
  fs.mkdirSync(review,{recursive:true});
  meta('','dir');
  for(const key of ['run','attack','idle'])await exportClip(key);
  publish('animation.json',json(manifest));
})().catch(e=>{console.error(e);process.exitCode=1});

