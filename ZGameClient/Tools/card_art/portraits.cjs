// UI-only idle exporter. Use the authored frames, original takes or layered
// animation sources, never the tiny battlefield textures. The battle atlas is independent.
const fs=require('node:fs'), path=require('node:path'), os=require('node:os');
const {execFileSync}=require('node:child_process');
const sharp=require('sharp'), assert=require('node:assert/strict');
const {rigs,poses}=require('./poses.cjs');
const project=path.resolve(__dirname,'../..'), output=path.join(project,'Content/B/card_hd');
const root=path.resolve(project,'../../..');
process.chdir(root);
const temp=fs.mkdtempSync(path.join(os.tmpdir(),'zcard-'));
const read=p=>JSON.parse(fs.readFileSync(p));
const {units}=read(project+'/Content/B/config/Landscape.json');
const check=process.argv.includes('--check'), selection=process.argv.slice(2).filter(a=>a!=='--check');
const demo='SrcTexture/demo/', char='SrcTexture/character2/';
const art={
  '1002_v2':i=>demo+'人族重装枪兵/animation_source/idle/'+i+'.png',
  '1006_v2':i=>demo+'人族皇家骑兵/animation_source_hd/idle/'+i+'.png',
  1001:i=>char+'人族盾兵/idle_'+String(i).padStart(4,'0')+'.png',
  1002:i=>demo+'人族枪兵/approved_blade_sweep/idle/'+i+'.png',
  1006:i=>demo+'人族重装骑兵/animation_source_hd/idle/'+i+'.png',
  2007:i=>char+'死亡骑士/idle_4x/hero_death_knight_'+String(i).padStart(4,'0')+'.png',
};
const cast={2001:'骷髅兵',2002:'丧尸',2003:'鬼魂',2004:'石像鬼',2005:'吸血鬼',2006:'死灵法师',
 '2001_v2':'骷髅勇士','2003_v2':'怨灵','2004_v2':'黑曜石石像鬼','2005_v2':'吸血鬼伯爵'};
function take(id) {
  if(id===1008) {
    const dir=char+'天使/';
    const clip=read(dir+'animation_source_registered/source.json').actions.idle;
    return [dir+clip.source,clip.frames.map(f=>f.sourceFrame0)];
  }
  if(id==='1008_v2')return [char+'炽天使/idle.mp4',[0,16,32,48,64,80]];
  if(id==='2010_v2')return ['outputs/yomi-tier2-motion/idle/A_very_subtle_loopable_IDLE_fo_2026-12-07T10-11-19.mp4',[16,32,48,64,80,96]];
  if(id===2010){
    const t=read('outputs/oni-tier1-motion/round2/source-review.json').takes.idle;
    return [t.sourceVideo,t.frames.map(v=>v.sourceFrame0)];
  }
  const base=char+cast[id]+'/';
  if(id===2006) return [base+'idle.mp4',[0,3,6,9,12,15,18,21,24,27,30,33,36,39]];
  const clip=read(base+'animation_source_registered/source.json').actions.idle;
  return [clip.sourceVideo,clip.sourceFrames0];
}
function video(id) {
  const [src,keys]=take(id);
  execFileSync(ffmpeg(),['-loglevel','error','-y','-i',src,'-vf',
    'select='+keys.map(i=>'eq(n\\,'+i+')').join('+'),'-fps_mode','passthrough',temp+'/'+id+'-%d.png']);
  return keys.map((_,i)=>temp+'/'+id+'-'+(i+1)+'.png');
}
function ffmpeg() {
  if(process.env.FFMPEG)return process.env.FFMPEG;
  try {
    execFileSync('ffmpeg',['-version'],{stdio:'ignore'});
    return 'ffmpeg';
  } catch {
    return execFileSync('python3',['-c','import imageio_ffmpeg; print(imageio_ffmpeg.get_ffmpeg_exe())'],{encoding:'utf8'}).trim();
  }
}

const clamp=t=>Math.max(0,Math.min(1,t));
// The two angel takes have a white background and white armour. Follow the
// outline from outside, keeping the light sections enclosed by ink or gold.
function angelMatte(data,w,h,advanced) {
  assert.deepEqual([w,h],[1280,720]);
  const seen=new Uint8Array(w*h), queue=new Uint32Array(w*h);
  const haloY=advanced?75:154;
  for(let i=0;i<w*h;i++) {
    const p=i*4, x=i%w, y=Math.floor(i/w);
    const halo=Math.abs(x-630)<127 && Math.abs(y-haloY)<50;
    seen[i]=+(halo ? data[p+2]<115 : data[p+1]<90);
  }
  for(let i=0;i<w*h;i++) {
    if(seen[i])continue;
    let n=1,white=0,center=false;
    queue[0]=i;seen[i]=1;
    for(let j=0;j<n;j++) {
      const a=queue[j];
      if(a===haloY*w+630)center=true;
      if(Math.min(data[4*a],data[4*a+1],data[4*a+2])>=245)white++;
      for(const b of [a-1,a+1,a-w,a+w]) {
        if(b<0||b>=w*h||seen[b])continue;
        seen[b]=1;queue[n++]=b;
      }
    }
    // The narrow gaps between the seraph's wings have dark antialiased rims.
    if(i!==0&&!center&&!(n>85&&white>.4*n))continue;
    for(let j=0;j<n;j++) {
      const a=queue[j],p=a*4,x=a%w,y=Math.floor(a/w);
      // UE paints the foot shadow. Only the halo has translucent spill.
      const glow=Math.abs(x-630)<167&&Math.abs(y-haloY)<77 ? clamp((data[p]-data[p+2]-6)/195) : 0;
      data[p]=255;data[p+1]=180;data[p+2]=35;data[p+3]=Math.round(255*glow**1.6);
    }
  }
}
function matte(id,data,w,h) {
  if(id===1008||id==='1008_v2')return angelMatte(data,w,h,id==='1008_v2');
  // Film gates ignore the corner of the source slate. Each take has a fixed
  // backing colour. Preserve the green fire inside the necromancer's silhouette.
  const bg=[...data.subarray((100*w+20)*4,(100*w+20)*4+3)];
  for(let i=0;i<w*h;i++) {
    const p=i*4,x=i%w,y=Math.floor(i/w);
    if(x<(w<900?104:154)||x>w-70){data[p+3]=0;continue;}
    let r=data[p],g=data[p+1],b=data[p+2],a=1;
    if(id===2001) a=clamp((Math.max(r,g,b)-5)/17);
    else if(id===2010 || id==='2010_v2') {
      a=1-clamp((Math.min(g,b)-r-12)/112);
      if(a<1){g=Math.min(g,r+12);b=Math.min(b,r+21);}
    } else if(id===2006) {
      const delta=Math.max(Math.abs(r-bg[0]),Math.abs(g-bg[1]),Math.abs(b-bg[2]));
      const flame=(x<530&&y<278 || x>730&&y<402 || x>=530&&x<=730&&y>175&&y<310) && (r>93 || b>98 || g>186);
      a=flame ? clamp((delta-8)/45) : 1-clamp((g-Math.max(r,b)-8)/45);
      if(!flame&&a<1)g=Math.min(g,Math.max(r,b)+5);
    } else if(id==='2001_v2' && y>=602) {
      a=1-clamp((g-Math.max(r,b)-4)/22);
      g=Math.min(g,Math.max(r,b)+4);
    } else {
      const d=g-Math.max(r,b);
      a=1-clamp((d-14)/Math.max(50,(bg[1]-Math.max(bg[0],bg[2]))*.66));
      if(d>10)g=Math.min(g,Math.max(r,b)+10);
    }
    data[p]=r;data[p+1]=g;data[p+2]=b;data[p+3]=Math.round(255*a);
  }
}

function bounds(data,w,h,threshold=100) {
  let l=w,t=h,r=0,b=0;
  for(let i=0;i<w*h;i++)if(data[4*i+3]>=threshold){
    const x=i%w,y=Math.floor(i/w);
    l=Math.min(l,x);r=Math.max(r,x+1);t=Math.min(t,y);b=Math.max(b,y+1);
  }
  assert(l<r&&t<b);
  return [l,t,r,b];
}
function union(boxes){
  return [0,1,2,3].map(k=>(k<2?Math.min:Math.max)(...boxes.map(b=>b[k])));
}
const raw=(data,width,height)=>sharp(data,{raw:{width,height,channels:4}});
async function frame(src,id) {
  const {data,info:{width:w,height:h}}=await sharp(src).ensureAlpha().raw().toBuffer({resolveWithObject:true});
  if(!art[id]&&!rigs[id])matte(id,data,w,h);
  // Triangular colour spill in the capture of the spear and mounted knight.
  if (id===1002 || id===1006 || id==='1002_v2') for(let p=0;p<data.length;p+=4) {
    const excess=Math.min(data[p],data[p+2])-data[p+1];
    if(excess>11) {
      data[p]=Math.min(data[p],data[p+1]+13);
      data[p+2]=Math.min(data[p+2],data[p+1]+10);
      if(excess>55)data[p+3]=0;
    }
  }
  // Cull isolated matte islands in source space. Keep detached ornaments.
  const seen=new Uint8Array(w*h),queue=new Uint32Array(w*h);
  for(let i=0;i<w*h;i++){
    if(seen[i]||data[4*i+3]<16)continue;
    let n=1;queue[0]=i;seen[i]=1;
    for(let k=0;k<n;k++){
      const a=queue[k];
      for(const j of [a-1,a+1,a-w,a+w]){
        if(j<0||j>=w*h||seen[j]||data[4*j+3]<16)continue;
        queue[n++]=j;seen[j]=1;
      }
    }
    if(n<Math.max(12,w*h*.000055))for(let k=0;k<n;k++)data[4*queue[k]+3]=0;
  }
  for(let p=3;p<data.length;p+=4)if(data[p]<16)data[p]=0;
  return {data,w,h,box:bounds(data,w,h,24)};
}

function publish(file,bytes) {
  if(fs.existsSync(file)&&fs.readFileSync(file).equals(bytes))return;
  assert(!check,'Out of sync: '+file);
  fs.mkdirSync(path.dirname(file),{recursive:true});
  fs.writeFileSync(file,bytes);
}
async function render(unit) {
  const {id,clips}=unit, count=clips.idle.length;
  const files=art[id]?clips.idle.map((_,i)=>art[id](i+1)):rigs[id]?await poses(id,count):video(id);
  assert.equal(files.length,count);
  const frames=[];
  for (const f of files) frames.push(await frame(f,id));
  const [l,t,r,b]=union(frames.map(f=>f.box));
  const size=Math.max(r-l,b-t)+10;
  assert(size>256,'Missing high resolution source '+unit.name);
  const left=Math.floor((l+r-size)/2),top=Math.floor((t+b-size)/2);
  const folder=output+'/'+id;
  const boxes=[];
  for (const [i,{data,w,h}] of frames.entries()){
    // One camera per clip, with guard pixels for filtering. Sample the original
    // texture once into the 256px game sprite, all filtering is alpha-weighted.
    const x0=Math.max(0,left),x1=Math.min(w,left+size),y0=Math.max(0,top),y1=Math.min(h,top+size);
    const bytes=Buffer.alloc(size*size*4);
    for(let y=y0;y<y1;y++)data.copy(bytes,((y-top)*size+x0-left)*4,(y*w+x0)*4,(y*w+x1)*4);
    const game=await raw(bytes,size,size).resize(238,238,{kernel:'lanczos3'}).extend({top:9,right:9,left:9,bottom:9,background:'#00000000'}).raw().toBuffer();
    for(let p=3;p<game.length;p+=4)if(game[p]<20)game.fill(0,p-3,p+1);
    const box=bounds(game,256,256);
    boxes.push(box);
    publish(folder+'/'+(i+1)+'.png',await raw(game,256,256).png({compressionLevel:9}).toBuffer());
  }
  console.log(id,unit.name,count,'source',r-l,b-t,'bounds',union(boxes),'feet',boxes.map(b=>b[3]).join(','));
}

(async()=>{
  for(const unit of units) {
    if(!selection.length || selection.includes(String(unit.id))) await render(unit);
    const advanced=unit.id+'_v2';
    if(selection.length && !selection.includes('advanced') && !selection.includes(advanced)) continue;
    if(unit.advPortrait) await render({...unit.advPortrait,id:advanced,name:unit.advName});
    else if(unit.advName && fs.existsSync(char+unit.advName+'/image.png')) {
      // A standalone card illustration does not add a clip to the battlefield roster.
      const file=char+unit.advName+'/image.png';
      const {width,height,hasAlpha}=await sharp(file).metadata();
      assert.deepEqual([width,height,hasAlpha],[256,256,true],file);
      publish(output+'/'+advanced+'/1.png',fs.readFileSync(file));
    }
  }
})().finally(()=>fs.rmSync(temp,{recursive:true,force:true}));
