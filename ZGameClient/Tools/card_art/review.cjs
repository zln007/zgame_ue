// Diagnostic output only. Saved/Review never ships in the game's Content directory.
const fs=require('node:fs'),path=require('node:path'),sharp=require('sharp'),assert=require('node:assert/strict');
const project=path.resolve(__dirname,'../..'), B=project+'/Content/B', root=B+'/card_hd';
const review=project+'/Saved/Review/CardHD', {units,neutralUnits=[]}=require(B+'/config/Landscape.json');
const layout=require(root+'/layout.json');
fs.mkdirSync(review,{recursive:true});
async function grid(images,cols,size,name,bg='#343046') {
  const width=cols*size,height=Math.ceil(images.length/cols)*size;
  const layers=await Promise.all(images.map(async(file,i)=>({
    input:await sharp(file).resize(size-4,size-4,{fit:'contain',background:'#00000000'}).png().toBuffer(),
    left:(i%cols)*size+2,top:Math.floor(i/cols)*size+2
  })));
  await sharp({create:{width,height,channels:3,background:bg}}).composite(layers).png().toFile(review+'/'+name+'.png');
}
(async()=>{
  const groups=[],frames=[],covers=[],groupsById=new Map();
  for(const u of [...units,...neutralUnits])for(const f of [u,u.advPortrait].filter(Boolean)){
    const active=layout[f.dir];
    assert.equal(active?.frames,f.clips.idle.length,'UE would fall back to battlefield art: '+f.dir);
    const id=path.basename(active.path),name=u===f?u.name:u.advName;
    groupsById.set(id,name);
    const files=f.clips.idle.map((ms,i)=>B+'/'+active.path+'/'+(i+1)+'.png');
    const gif=review+'/'+id+'.gif';
    const images=await Promise.all(files.map(file=>sharp(file).flatten({background:'#363248'}).png().toBuffer()));
    await sharp(images,{join:{animated:true}}).gif({delay:f.clips.idle,loop:0,keepDuplicateFrames:true,dither:0}).toFile(gif);
    const metadata=await sharp(gif,{animated:true}).metadata();
    assert.equal(metadata.pages,files.length,id);
    assert(new Set(images.map(buf=>buf.toString('base64'))).size>1,'static clip '+id);
    frames.push(...files);covers.push(files[0]);
    const link=file=>path.relative(review,file);
    groups.push('<article><h2>'+name+' <small>'+files.length+' 帧</small></h2><div class="frames"><a href="'+id+'.gif"><img src="'+id+'.gif" alt="'+name+'待机动画"><span>循环播放</span></a>'+
       files.map((file,i)=>'<a href="'+link(file)+'"><img loading="lazy" src="'+link(file)+'" alt="'+name+' '+(i+1)+'"><span>'+(i+1)+' · '+f.clips.idle[i]+' ms</span></a>').join('')+'</div></article>');
  }
  const icons=fs.readdirSync(root+'/icons').filter(f=>f.endsWith('.png')).sort().map(f=>root+'/icons/'+f);
  await grid(icons,8,96,'Icons');
  await grid(covers,6,206,'Units');
  for(let i=0;i<frames.length;i+=48)await grid(frames.slice(i,i+48),8,154,'Frames'+(1+i/48));
  const shots=[];
  const previous=id=>id==='2002_v2'&&fs.existsSync(review+'/Previous/Armored/'+id+'.gif')
    ? 'Previous/Armored/' : 'Previous/';
  const updated=[...groupsById.keys()]
    .filter(id=>['png','gif'].every(ext=>fs.existsSync(review+'/'+previous(id)+id+'.'+ext)));
  let compare='';
  if(updated.length){
    const pairs=updated.flatMap(id=>[review+'/'+previous(id)+id+'.png',root+'/'+id+'/1.png']);
    await grid(pairs,Math.min(4,pairs.length),260,'BeforeAfter');
    compare='<div class="comparisons">'+updated.map(id=>'<div><h2>'+groupsById.get(id)+'</h2><div class="pair">'+
      [previous(id),''].map((folder,n)=>'<a href="'+folder+id+'.gif"><img src="'+folder+id+'.gif" alt="'+(n?'新版':'旧版')+'"><span>'+(n?'新版':'旧版')+'</span></a>').join('')+'</div></div>').join('')+'</div>';
  }
  await grid(['2002','2002_v2'].map(id=>root+'/'+id+'/1.png'),2,260,'ZombieEvolution');
  await grid(Array.from({length:layout.zombie_v2.frames},(_,i)=>root+'/2002_v2/'+(i+1)+'.png'),3,260,'ZombieKingIdle');
  for (const [id,name] of [['2002_v2','尸王'],['1008_v2','炽天使'],['2002','丧尸'],['1008','天使'],
                           ['1006','重装骑兵'],['1005','自爆兵'],['1006_v2','皇家骑兵'],['2007','死亡骑士'],
                           ['2007_v2','黑暗统领'],['2010','鬼武者'],['2005','吸血鬼'],['2005_v2','吸血鬼伯爵'],['1005_v2','死士']]) {
    const desktop='CardArt-Desktop-'+id+'.png',mobile='CardArt-Mobile-'+id+'.png';
    if ([desktop,mobile].every(file=>fs.existsSync(project+'/Saved/Screenshots/MacEditor/'+file)))
      shots.push({name,desktop:'../../Screenshots/MacEditor/'+desktop,mobile:'../../Screenshots/MacEditor/'+mobile});
  }
  const page=fs.readFileSync(__dirname+'/review.html','utf8')
    .replace('__COMPARE__',()=>compare)
    .replace('__SHOTS__',JSON.stringify(shots))
    .replace('__COUNTS__',groups.length+' 套待机动作 · '+frames.length+' 帧 · '+icons.length+' 个图标')
    .replace('__GROUPS__',()=>groups.join(''));
  fs.writeFileSync(review+'/index.html',page);
  console.log('Review:',frames.length,'frames',groups.length,'GIFs',icons.length,'icons');
})();
