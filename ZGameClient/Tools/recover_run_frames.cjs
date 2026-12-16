// Recover approved run takes using the original frame indices and one camera
// transform per take. The existing keyed cels constrain edge cleanup and identity.
const path = require('node:path'), fs = require('node:fs'), assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process'), {createHash} = require('node:crypto');
const sharp = require(require.resolve('sharp',{paths:[__dirname,path.join(__dirname,'card_art')]}));
const game = path.resolve(__dirname,'..');
const catalog = path.resolve(game,'../../../SrcTexture/demo/战场跑步高清源帧');
const raw = path.resolve(process.argv[2] || path.join(catalog,'source'));
const specs = JSON.parse(fs.readFileSync(path.join(raw,'sources.json')));
const out = process.env.RUN_MASTERS || catalog;
const ffmpeg = process.env.FFMPEG || (() => {
  try { execFileSync('ffmpeg',['-version'],{stdio:'ignore'}); return 'ffmpeg'; }
  catch { return execFileSync('python3',['-c','import imageio_ffmpeg; print(imageio_ffmpeg.get_ffmpeg_exe())'],{encoding:'utf8'}).trim(); }
})();
const read = file => JSON.parse(fs.readFileSync(file,'utf8'));
const sha = data => createHash('sha256').update(data).digest('hex');
const clamp = value => Math.min(1,Math.max(0,value));
const density=3;
function decode(file,picks) {
  const filter='select='+picks.map(i=>'eq(n\\,'+i+')').join('+');
  const bytes=execFileSync(ffmpeg,['-nostdin','-loglevel','error','-i',file,'-vf',filter,
    '-fps_mode','passthrough','-c:v','png','-f','image2pipe','-'],{maxBuffer:80*1024*1024});
  const frames=[];
  // Each image2pipe PNG is delimited by its IEND chunk, not a byte search.
  for(let i=0;i<bytes.length;) {
    const start=i;
    assert.equal(bytes.readUInt32BE(i),0x89504e47); i+=8;
    while(i<bytes.length) {
      const len=bytes.readUInt32BE(i), type=bytes.toString('ascii',i+4,i+8);
      i+=len+12;
      if(type==='IEND')break;
    }
    frames.push(bytes.subarray(start,i));
  }
  assert.equal(frames.length,picks.length,file);
  return frames;
}
async function extract(unit,frame,clip,n,spec,folder) {
  const {data,info:{width,height}} = await sharp(frame).removeAlpha().raw().toBuffer({resolveWithObject:true});
  const [l,t,r,b]=clip.frameCropBoxes?.[n]||clip.cropBox;
  const [ox,oy]=clip.canvasOrigin;
  const [scale,dx,dy]=spec.transform;
  const w=r-l,h=b-t,W=w*density,H=h*density;
  const old=fs.readFileSync(path.join(folder,'run',clip.frames[n]));
  const matte=await sharp(old).ensureAlpha().resize(W,H).raw().toBuffer();
  const sw=Math.round(w/scale), sh=Math.round(h/scale);
  const x0=Math.round((ox+l-dx)/scale), y0=Math.round((oy+t-dy)/scale);
  const plane=Buffer.alloc(sw*sh*4);
  const key=spec.key;
  for(let y=0;y<sh;y++)for(let x=0;x<sw;x++){
    const X=x+x0,Y=y+y0;
    if(X<0||Y<0||X>=width||Y>=height)continue;
    const p=3*(Y*width+X),i=4*(y*sw+x);
    let R=data[p],G=data[p+1],B=data[p+2];
    const mx=Math.floor((x+.5)*W/sw),my=Math.floor((y+.5)*H/sh);
    const m=matte[(my*W+mx)*4+3]/255;
    if(m===0)continue;
    let a=1;
    if(key==='black') a=clamp((Math.max(R,G,B)-5)/13);
    if(key==='magenta') {
      a=clamp(1-(Math.min(R,B)-G-10)/110);
      if(a<.99){R=Math.min(R,G+20);B=Math.min(B,G+20);}
    }
    if(key==='cyan') {
      a=clamp(1-(Math.min(G,B)-R-23)/85);
      if(a<.99){G=Math.min(G,R+21);B=Math.min(B,R+31);}
    }
    if(key==='green'||key==='zombie'){
      a=clamp(1-(G-Math.max(R,B)-13)/(key==='zombie'?74:95));
      if(a<.99 && (m<.94 || key==='green'))G=Math.min(G,Math.max(R,B)+13);
    }
    // Never key away dark armor, green skin or magic inside the approved shape.
    a=Math.min(clamp(m*2.6),Math.max(a,clamp((m-.72)/.20)));
    if(a<=.015)continue;
    plane[i]=R;plane[i+1]=G;plane[i+2]=B;plane[i+3]=Math.round(255*a);
  }
  const img=await sharp(plane,{raw:{width:sw,height:sh,channels:4}})
    .resize(W,H,{fit:'fill',kernel:'lanczos3'}).raw().toBuffer();
  let same=0,total=0,err=0,ink=0;
  for(let i=0;i<img.length;i+=4){
    const a=img[i+3],b=matte[i+3];
    // This take predates the approved ember unit's red eyelids. Carry just
    // that small retouch across; keep the source face and fire elsewhere.
    if(unit==='deathsworn'){
      const x=(i/4%W)/density,y=Math.floor(i/4/W)/density;
      if(x>16 && x<33 && y>27 && y<35 && b>220 && a>220){
        const weight=clamp((matte[i]-matte[i+1]-25)/50);
        for(let c=0;c<3;c++)img[i+c]=Math.round(img[i+c]*(1-weight)+matte[i+c]*weight);
      }
    }
    if(a>=96||b>=96)total++;
    if(a>=96&&b>=96)same++;
    if(a>217&&b>217){
      for(let c=0;c<3;c++)err+=Math.abs(img[i+c]-matte[i+c]);
      ink+=3;
    }
    if(!a)img[i]=img[i+1]=img[i+2]=0;
  }
  const png=await sharp(img,{raw:{width:W,height:H,channels:4}}).png({compressionLevel:9}).toBuffer();
  return {png,meta:{file:clip.frames[n],index:spec.indices[n],base:sha(old),sha256:sha(png),
    overlap:Number((same/total).toFixed(4)),rgbError:Number((err/ink).toFixed(3))}};
}
(async()=>{
  for(const [unit,spec] of Object.entries(specs)){
    if(process.argv.length>3&&!process.argv.slice(3).includes(unit))continue;
    // Their latest takes are already registered directly from the new videos.
    if(unit==='angel' || unit==='angel_v2')continue;
    const video=path.join(raw,spec.file),folder=path.join(game,'Content/B/battleunits',unit);
    assert.equal(sha(fs.readFileSync(video)),spec.sha256,unit);
    const clip=read(path.join(folder,'animation.json')).actions.run;
    assert.equal(spec.indices.length,clip.frameCount);
    assert(spec.indices.every((n,i)=>!i||n>spec.indices[i-1]));
    const inputs=decode(video,spec.indices),renders=[];
    for(const [n,frame] of inputs.entries())renders.push(await extract(unit,frame,clip,n,spec,folder));
    const frames=renders.map(r=>r.meta),worst=Math.min(...frames.map(f=>f.overlap)),error=Math.max(...frames.map(f=>f.rgbError));
    console.log(unit,frames.length,'min IoU',worst,'max RGB',error);
    if(!(worst>.91 && error<26)){console.error('Registration mismatch',unit);process.exitCode=1;continue;}
    const dest=path.join(out,unit);
    fs.mkdirSync(dest,{recursive:true});
    for(const r of renders)fs.writeFileSync(path.join(dest,r.meta.file),r.png);
    fs.writeFileSync(path.join(dest,'source.json'),JSON.stringify({...spec,density,durationMs:clip.durationMs,frames},null,2)+'\n');
  }
})().catch(e=>{console.error(e);process.exitCode=1});
