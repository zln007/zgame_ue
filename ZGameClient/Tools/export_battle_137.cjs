// UE battlefield only. Resolve validated master frames once into the target-size
// registration canvas. Never sample a previous frames137 export.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const {createHash} = require('node:crypto');
const {runDensity,clarifyRun} = require('./run_sampling.cjs');
const {battleRatio,cleanMatte,sameExport} = require('./battle_sprite.cjs');
const {removeWindupTrail,heavyImpact} = require('./cavalry_attack.cjs');
const hash = file => createHash('sha256').update(fs.readFileSync(file)).digest('hex');
const sharp = require(require.resolve('sharp', {paths:[__dirname,path.join(__dirname,'card_art')]}));
const project = path.resolve(__dirname, '..'), root = path.join(project,'ArtSource/battleunits');
const review = path.join(project,'Saved/Review/Battle137');
const read = f => JSON.parse(fs.readFileSync(f,'utf8'));
const {units,neutralUnits=[]} = read(path.join(project,'Content/B/config/Landscape.json'));
const roster = [...units,...neutralUnits];
const check = process.argv.includes('--check'), stage = process.argv.includes('--stage');
const destination = stage ? path.join(review,'staging') : path.join(project,'Content/B/battleunits');
const select = process.argv.slice(2).filter(s=>!s.startsWith('--'));
const size=137, foot=[68.5,90], ratio=battleRatio;
// The bomber masters (logicalGroundAnchor) and cavalry (CAVALRY_FOOT_ROW)
// both register at y=72 on the 76px canvas. Shift whole clips after sampling.
const footAt72 = new Set(['knight','knight_v2','deathsworn','deathsworn_v2']);
// Crop coordinates are physical texels. The pivot, motion and foot line stay
// in 137-unit space. Never enlarge a limited-resolution production take.
const maxSide=Math.round(size*2.5);
const rawSquare = width => ({width,height:width,channels:4});
const all = roster.flatMap(u=>u.advPortrait ? [u,{...u.advPortrait,name:u.advName}] : [u]);
{
  const dir='zombie_v2/decay', name='尸王 · 腐化';
  const skin=read(path.join(root,dir,'animation.json'));
  all.push({dir,name,skin,clips:Object.fromEntries(Object.entries(skin.actions).map(([a,c])=>[a,c.durationMs]))});
}
const jobs = select.length ? all.filter(u=>select.includes(u.dir)) : all;
assert(jobs.length && select.every(name=>jobs.some(u=>u.dir===name)),'Unknown battle appearance');
const titles={idle:'待机',run:'移动',attack:'普攻',attack2:'普攻（未附魔）','skill/skill5_1':'冲锋收尾'};
const safe=s=>s.replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;');
const slug=s=>s.replaceAll('/','-');
const exists=fs.existsSync;
const pixels = file => sharp(file).ensureAlpha().raw().toBuffer({resolveWithObject:true});
const tracks = unit => {
  const clips = {...unit.clips,...Object.fromEntries((unit.skillClips||[]).map(c=>[c.action,c.durationMs]))};
  // Keep the reviewed saber raise packaged while the skill slots remain unassigned.
  if (unit.dir==='ghost_captain' || unit.dir==='ghost_captain_v2')
    clips['skill/skill1'] ??= read(path.join(root,unit.dir,'skill/skill1/animation.json')).clip.durationMs;
  return clips;
};
const sum = xs => xs.reduce((s,n)=>s+n,0);
function put(file, data, strict=check) {
  if (typeof data==='string') data=Buffer.from(data);
  if(sameExport(file,data))return;
  assert(!strict,'Out of sync: '+file);
  fs.mkdirSync(path.dirname(file),{recursive:true});
  fs.writeFileSync(file,data);
}
function bounds(data,w,h,threshold=1){
  let l=w,t=h,r=0,b=0;
  for(let y=0;y<h;y++) for(let x=0;x<w;x++){
    if(data[(y*w+x)*4+3]<threshold)continue;
    l=Math.min(l,x);t=Math.min(t,y);r=Math.max(r,x+1);b=Math.max(b,y+1);
  }
  return r>l ? [l,t,r,b] : null;
}
function blit(src,w,h,out,W,H,x,y){
  assert(x>=0 && x+w<=W && y>=0 && y+h<=H);
  for(let j=0;j<h;j++)src.copy(out,4*((y+j)*W+x),4*j*w,4*(j+1)*w);
}
function trackSource(unit,act,times){
  const base=path.join(root,unit.dir);
  let clip;
  if(unit.skin) clip=unit.skin.actions[act];
  else if(act.startsWith('skill/')) clip=read(path.join(base,act,'animation.json')).clip;
  else if(exists(path.join(base,'animation.json'))) clip=read(path.join(base,'animation.json')).actions[act];
  if(clip) assert.deepEqual(clip.durationMs,times,unit.dir+'/'+act);
  const files=times.map((_,i)=>(i+1)+'.png');
  // These takes are registered directly from video at the final density.
  const name={grim_reaper:'死神',scales_arbiter:'天秤判官',death_knight:'死亡骑士',death_knight_v2:'黑暗统领',angel:'天使',angel_v2:'炽天使',
    necromancer:'死灵法师',necromancer_v2:'死灵教主',oni_samurai:'鬼武者',oni_samurai_v2:'黄泉将军',
    ghost_captain:'幽灵船长',ghost_captain_v2:'幽冥提督',
    ghost_tamer:'御鬼者',ghost_tamer_v2:'半神御鬼者',knight:'人族重装骑兵'}[unit.dir];
  if(name){
    const take=path.resolve(project,'../../../SrcTexture/character2',name,'animation_source_registered');
    const spec=read(path.join(take,'source.json'));
    assert.equal(spec.unit,unit.dir);
    const track=spec.actions[act]??spec.skillActions[act];
    if(track){
      assert.deepEqual(spec.pivot,foot);
      assert.equal(track.flipped,act==='run' && unit.dir.startsWith('angel'));
      assert.equal(track.loop,clip.loop);
      for(const k of ['hitFrame','hitTimeMs','releaseFrame','releaseTimeMs'])assert.equal(track[k],clip[k]);
      assert.deepEqual(track.frames.map(f=>f.durationMs),times);
      const raster=act==='run'?size*runDensity:maxSide;
      assert.equal(track.hdSide,raster);
      const folder=path.join(take,'hd',act);
      for(const [i,f] of files.entries())
        assert.equal(hash(path.join(folder,f)),track.frames[i].hdSha256,'Changed registered frame: '+act+'/'+f);
      return {folder,clip,files,tier:'registered-hd',density:raster/size,sourceSide:raster,raster,origin:[0,0]};
    }
  }
  const tier=['hd3',''].find(d=>files.every(f=>exists(path.join(base,d,act,f))));
  assert(tier!==undefined,unit.dir+'/'+act);
  const master=path.resolve(project,'../../../SrcTexture/demo/战场跑步高清源帧',unit.dir);
  const registered=act==='run' && !unit.skin && exists(path.join(master,'source.json'));
  if(registered){
    const spec=read(path.join(master,'source.json'));
    assert.equal(spec.density,3);
    assert.deepEqual(spec.durationMs,times);
    assert.equal(spec.frames.length,files.length);
    for(const [i,f] of files.entries()){
      assert.equal(spec.frames[i].base,hash(path.join(base,act,f)),'Stale run poses: '+unit.dir);
      assert.equal(spec.frames[i].sha256,hash(path.join(master,f)),'Run master changed: '+unit.dir);
    }
  }
  const density=registered ? 3 : unit.skin ? clip.density : tier==='hd3'?3:1;
  // A mounted charge reaches behind the rider, its finisher reaches in front.
  // Change only the working window per clip, never the pose or the scale.
  const origin=unit.dir==='knight_v2' ? ({'skill/skill5':[-10,0],'skill/skill5_1':[37,0]})[act] : null;
  const sourceSide=Math.round(size*density/ratio);
  const raster=Math.min(act==='run'?size*runDensity:maxSide,sourceSide);
  const folder=registered?master:path.join(base,tier,act);
  return {folder,clip,files,tier:registered?'run-master':tier,density,sourceSide,raster,origin:origin||[0,0]};
}
async function render(unit,act,i,source) {
  const {folder,clip,files,density,origin}=source;
  const f=path.join(folder,files[i]);
  const {data,info:{width:w,height:h,channels}}=await pixels(f);
  assert.equal(channels,4);
  if(unit.dir==='knight_v2' && act==='attack' && !source.tier){
    const beforeHit=clip.hitFrame-(i+1);
    if(beforeHit===2 || beforeHit===1)removeWindupTrail(data,w,h);
  }
  const extent=bounds(data,w,h);
  let px,py;
  if(source.tier==='registered-hd'){
    assert.deepEqual([w,h],[source.raster,source.raster],f);
    [px,py]=foot.map(v=>v*density);
  } else if(unit.skin) [px,py]=clip.frames[i].pivot;
  else {
    assert(clip,f);
    const [l,t,r,b]=clip.frameCropBoxes?.[i]||clip.cropBox;
    assert.equal(w,(r-l)*density,f);assert.equal(h,(b-t)*density,f);
    const [ox,oy]=clip.canvasOrigin||[0,0];
    px=(38-l-ox)*density;py=(76-t-oy)*density;
  }
  const {sourceSide:side,raster}=source;
  const x=Math.round((foot[0]-origin[0])*side/size-px);
  const y=Math.round((foot[1]-origin[1])*side/size-py);
  const plate=Buffer.alloc(side*side*4);
  if(extent){
    const [l,t,r,b]=extent;
    assert(x+l>=0 && y+t>=0 && x+r<=side && y+b<=side,'Outside canvas: '+f);
    for(let j=t;j<b;j++)data.copy(plate,4*((y+j)*side+x+l),4*(j*w+l),4*(j*w+r));
  } else assert(/^deathsworn(_v2)?$/.test(unit.dir) && act==='attack' && i===files.length-1,'Empty source '+f);
  // Some legacy mattes still hold green-screen RGB beneath zero alpha.
  for(let j=0;j<plate.length;j+=4)if(!plate[j+3])plate[j]=plate[j+1]=plate[j+2]=0;
  const rgba = raster===side ? plate : await sharp(plate,{raw:rawSquare(side)})
    .resize(raster,raster,{kernel:'lanczos3'}).raw().toBuffer();
  if(act==='run')clarifyRun(rgba,raster);
  cleanMatte(rgba,raster);
  if(unit.dir==='knight' && act==='attack' && source.tier!=='registered-hd')await heavyImpact(rgba,raster,i+1-clip.hitFrame);
  let box=bounds(rgba,raster,raster);
  if(!box){
    assert(!extent,'Lost pose '+f);
    box=[x,y,x+1,y+1]; // the intentional transparent hold at the end of a detonation
  }
  const [left,top,right,bottom]=box;
  assert(Math.min(left,top,raster-right,raster-bottom)>0,'No safety margin '+f+' '+box);
  const png=await sharp(rgba,{raw:rawSquare(raster)}).extract({left,top,width:right-left,height:bottom-top})
    .png({compressionLevel:9}).toBuffer();
  return {png,box};
}
async function exportUnit(unit){
  const {dir}=unit;
  const out=path.join(destination,dir,'frames137');
  if (check && !stage) {
    for (const old of ['animation.json','idle','run','attack','attack2','skill','hd','hd3']) {
      const file=path.join(destination,dir,old);
      assert(!exists(file),'Move production clips out of Content and into ArtSource/battleunits: '+file);
    }
  }
  if(dir==='shieldman'){
    execFileSync(process.execPath,[path.join(__dirname,'export_infantry_137.cjs'),...(check?['--check']:[]),...(stage?['--stage']:[])]);
    return out;
  }
  const info={unit:dir,size,pivot:foot,density:maxSide/size,effectScale:ratio,actions:{}};
  const pending=[];
  for(const [act,times] of Object.entries(tracks(unit))) {
    if(!times.length)continue;
    const source=trackSource(unit,act,times);
    const {clip,files,origin,tier}=source;
    const a=info.actions[act]={frameCropBoxes:[],density:source.raster/size,durationMs:times,loop:clip?.loop??(act!=='attack'),sourceTier:tier||'original'};
    const footShift=footAt72.has(dir) && tier!=='registered-hd'?Math.round((76-72)*ratio*a.density):0;
    if(origin.some(Boolean))a.canvasOrigin=origin;
    for(const name of ['hit','release']){
      const frame=clip?.[name+'Frame'];
      if(frame==null)continue;
      const ms=clip[name+'TimeMs'];
      assert(frame>=1 && frame<=times.length && Math.abs(sum(times.slice(0,frame-1))-ms)<.001,dir+'/'+act);
      a[name+'Frame']=frame;a[name+'TimeMs']=ms;
    }
    for(let i=0;i<times.length;i++){
      const {box:[l,t,r,b],png}=await render(unit,act,i,source);
      assert(b+footShift<source.raster,'No bottom margin: '+dir+'/'+act+'/'+files[i]);
      a.frameCropBoxes.push([l,t+footShift,r,b+footShift]);
      pending.push([path.join(act,files[i]),png]);
    }
  }
  const fresh=!check && !exists(out);
  const work=fresh?fs.mkdtempSync(path.join(review,'pending-')):out;
  for(const [rel,png] of pending)put(path.join(work,rel),png);
  if(!check){
    for(const [act,times] of Object.entries(tracks(unit))){
      const actDir=path.join(work,act);
      if(!exists(actDir))continue;
      for(const f of fs.readdirSync(actDir)){
        const m=/^(\d+)\.png$/.exec(f);
        if(m && Number(m[1])>times.length)fs.unlinkSync(path.join(actDir,f));
      }
    }
  }
  put(path.join(work,'animation.json'),JSON.stringify(info,null,2)+'\n');
  if(fresh){fs.mkdirSync(path.dirname(out),{recursive:true});fs.chmodSync(work,0o755);fs.renameSync(work,out);}
  return out;
}

// Re-read the actual PNGs. Reassemble on their common anchor for GIFs,
// contact sheets and the frame-by-frame review page.
async function inspect(unit,out){
  const m=read(path.join(out,'animation.json'));
  const {dir,name}=unit;
  assert.equal(m.density,maxSide/size);assert.equal(m.unit,dir);assert.equal(m.size,size);
  const entry={dir,name,clips:[],bytes:0,texels:0,frames:0};
  const expected=Object.entries(tracks(unit)).filter(([,times])=>times.length);
  assert.deepEqual(Object.keys(m.actions).sort(),expected.map(([act])=>act).sort());
  for(const [act,times] of expected){
    const a=m.actions[act],folder=path.join(out,act);
    assert.deepEqual(a.durationMs,times);
    assert.equal(a.frameCropBoxes.length,times.length);
    assert.equal(fs.readdirSync(folder).filter(f=>f.endsWith('.png')).length,times.length);
    const density=a.density??m.density, raster=Math.round(size*density);
    // Infantry is sampled directly from its approved masters by the dedicated exporter.
    const expectedRaster=dir==='shieldman' ? (act==='run'?size*runDensity:maxSide) : trackSource(unit,act,times).raster;
    assert.equal(raster,expectedRaster,dir+'/'+act);
    const poses=[],dims=[],heights=[];
    for(let n=0;n<times.length;n++){
      const [l,t,r,b]=a.frameCropBoxes[n];
      const file=path.join(folder,(n+1)+'.png');
      const {data,info:{width:w,height:h,channels}}=await pixels(file);
      assert.deepEqual([w,h,channels],[r-l,b-t,4],file);
      const box=bounds(data,w,h);
      if(!box)assert(/^deathsworn(_v2)?$/.test(dir)&&act==='attack'&&n===times.length-1&&w*h===1,file);
      else assert.deepEqual(box,[0,0,w,h],file);
      const buf=Buffer.alloc(raster*raster*4);
      blit(data,w,h,buf,raster,raster,l,t);
      const visible=bounds(data,w,h,96);
      if(visible)heights.push(visible[3]-visible[1]);
      // Only planted poses. The bomber disappears on impact and the blast extends below the boots.
      const planted=act==='idle'||(act==='attack' && (dir.startsWith('knight')||n+1<a.hitFrame));
      if(footAt72.has(dir) && planted){
        const ground=m.pivot[1]-(a.canvasOrigin?.[1]||0);
        assert(visible && Math.abs(ground-(t+visible[3])/density)<1,'Foot line: '+file);
      }
      dims.push([l,t,w,h]);
      poses.push(buf);
      entry.texels+=w*h;entry.frames++;entry.bytes+=fs.statSync(file).size;
      if(act==='idle'&&!n)entry.first=await sharp(buf,{raw:rawSquare(raster)}).resize(size,size).raw().toBuffer();
    }
    const id=slug(dir+'-'+act), delay=[];
    let elapsed=0,last=0;
    for(const ms of times){elapsed+=ms;const next=Math.round(elapsed/10)*10;delay.push(next-last);last=next;}
    const gif=await sharp(Buffer.concat(poses),{raw:{...rawSquare(raster),height:raster*poses.length,pageHeight:raster}})
      .flatten({background:'#46556a'}).gif({loop:0,delay,keepDuplicateFrames:true,effort:3}).toBuffer();
    const meta=await sharp(gif,{animated:true}).metadata();
    assert.equal(meta.pages||1,times.length,id);
    if(times.length>1)assert.deepEqual(meta.delay,delay,id);
    put(path.join(review,'gifs',id+'.gif'),gif,false);
    const cols=Math.min(8,poses.length),W=cols*raster,H=Math.ceil(poses.length/cols)*raster;
    const sheet=Buffer.alloc(W*H*4);
    poses.forEach((p,i)=>blit(p,raster,raster,sheet,W,H,i%cols*raster,Math.floor(i/cols)*raster));
    put(path.join(review,'sheets',id+'.png'),await sharp(sheet,{raw:{width:W,height:H,channels:4}})
      .flatten({background:'#46556a'}).png().toBuffer(),false);
    if(act==='idle')entry.idleHeight=Number((sum(heights)/heights.length/density).toFixed(2));
    entry.clips.push({act,id,times,dims,raster,density,source:a.sourceTier||'master',event:a.hitFrame||a.releaseFrame,
      href:path.relative(review,folder),label:dir==='oni_samurai_v2'&&act==='attack'?'普攻（冥炎刀）':titles[act]||'技能 '+act.split('/').pop().slice(5)});
  }
  console.log(dir,entry.frames,'frames',entry.idleHeight||'-','px',entry.bytes,'bytes');
  return entry;
}
async function report(list){
  const frameCount=sum(list.map(u=>u.frames)),clipCount=sum(list.map(u=>u.clips.length));
  const totals={forms:list.length,clips:clipCount,frames:frameCount,bytes:sum(list.map(u=>u.bytes)),texels:sum(list.map(u=>u.texels))};
  const portraits=list.filter(u=>u.first);
  const overview=Buffer.alloc(8*size*Math.ceil(portraits.length/8)*size*4);
  portraits.forEach((u,i)=>blit(u.first,size,size,overview,8*size,Math.ceil(portraits.length/8)*size,i%8*size,Math.floor(i/8)*size));
  if(portraits.length)put(path.join(review,'overview.png'),await sharp(overview,{raw:{width:8*size,height:Math.ceil(portraits.length/8)*size,channels:4}}).flatten({background:'#46556a'}).png().toBuffer(),false);
  for(const u of list)delete u.first;
  put(path.join(review,'audit.json'),JSON.stringify({totals,list},null,2)+'\n',false);
  console.log(JSON.stringify(totals));
  let html='<!doctype html><html lang="zh-CN"><meta charset="utf-8"><meta name="viewport" content="width=device-width,initial-scale=1"><title>战场兵种 · 全动作核对</title><style>*{box-sizing:border-box}body{margin:0;background:#161b25;color:#e8ecf1;font:15px system-ui}main{width:min(1400px,96%);margin:auto}header{position:sticky;top:0;background:#161b25f5;padding:14px 0;border-bottom:1px solid #444b5a;z-index:1}h1{font-size:23px;margin:0 0 9px}h2,a{color:#f7d389}h3{font-size:16px}button,select{background:#2c3445;color:inherit;border:1px solid #495672;padding:7px 11px;border-radius:5px;font:inherit;margin:3px}select{max-width:85%}span,p,small{color:#c3cddd}article{margin:26px 0 48px}section{margin:24px 0}.row{display:flex;flex-wrap:wrap;gap:9px}figure{background:#46556a;margin:0;overflow:hidden;border-radius:6px}figure:first-child{outline:2px solid #e6c185}figure a{display:block;width:212px;height:212px}figure a img{position:relative}figure>img{display:block}figcaption{font-size:12px;text-align:center;background:#283142;padding:7px 2px}b{color:#ffd584}</style><main><header><h1>战场兵种 · 全动作核对</h1><select id="unit"><option value="">全部外观</option>';
  for(const u of list)html+='<option value="'+u.dir+'">'+safe(u.name)+'</option>';
  html+='</select><select id="act"><option value="">全部动作</option><option value="idle">待机</option><option value="run">移动</option><option value="attack">普攻</option><option value="skill">技能</option></select> <span>'+list.length+' 套外观 · '+clipCount+' 组动作 · '+frameCount+' 帧</span></header><p>每组首格为循环 GIF，其后为按脚点还原的全部帧。点击单帧查看透明原图，数字为序号、裁后尺寸及毫秒。尸王原版 28 帧单独核对。实战使用尸王腐化外观和天使向右平飞的 8 帧循环。</p><a href="overview.png">待机体量总览</a>';
  for(const u of list){
    html+='<article data-unit="'+u.dir+'"><h2>'+safe(u.name)+'　<small>'+u.frames+' 帧'+(u.idleHeight?' · 待机平均逻辑高度 '+u.idleHeight+'':'')+'</small></h2>';
    for(const c of u.clips){
      html+='<section data-act="'+c.act==='attack2'?'attack':c.act.split('/')[0]+'"><h3>'+c.label+'　'+c.density.toFixed(2)+'×　'+c.times.length+' 帧 · '+Math.round(sum(c.times))+' ms　<a href="sheets/'+c.id+'.png">全帧拼图</a></h3><div class="row"><figure><img loading="lazy" width="212" height="212" src="gifs/'+c.id+'.gif"><figcaption>循环预览</figcaption></figure>';
      c.dims.forEach(([l,t,w,h],i)=>{
        const f=c.href+'/'+(i+1)+'.png';
        html+='<figure><a href="'+f+'"><img loading="lazy" style="left:'+(l*100/c.raster)+'%;top:'+(t*100/c.raster)+'%;width:'+(w*100/c.raster)+'%" src="'+f+'"></a><figcaption>'+(c.event===i+1?'<b>◆ '+(i+1)+'</b>':i+1)+' · '+w+'×'+h+' · '+Math.round(c.times[i])+'</figcaption></figure>';
      });
      html+='</div></section>';
    }
    html+='</article>';
  }
  html+='</main><script>const unit=document.querySelector("#unit"),act=document.querySelector("#act");function filter(){for(const u of document.querySelectorAll("article")){for(const s of u.querySelectorAll("section"))s.hidden=!!act.value&&act.value!==s.dataset.act;u.hidden=!!unit.value&&unit.value!==u.dataset.unit||!u.querySelector("section:not([hidden])")}scrollTo(0,0)}unit.onchange=act.onchange=filter</script></html>';
  put(path.join(review,'index.html'),html,false);
}
(async()=>{
  fs.mkdirSync(review,{recursive:true});
  const list=[];
  for(const unit of jobs)list.push(await inspect(unit,await exportUnit(unit)));
  if(!select.length)await report(list);
})().catch(e=>{console.error(e);process.exitCode=1});

