// Rebuild the interactive review from the exported PNGs and, when available,
// the actual Dev Automation screenshots of the same poses.
const fs=require('node:fs'), path=require('node:path'), sharp=require('sharp'),assert=require('node:assert/strict');
const project=path.resolve(__dirname,'../..');
const src=project+'/Content/B/battleunits/zombie_v2/decay', review=project+'/Saved/Review/ZombieKing';
const shots=project+'/Saved/Screenshots/MacEditor';
const {actions}=require(src+'/animation.json');
const game={};
(async()=>{
  let start=0;
  for(const action of ['idle','run','attack']){
    const clip=actions[action];
    for(let i=0;i<clip.frames.length;i++){
      const bytes=fs.readFileSync(src+'/'+action+'/'+(i+1)+'.png');
      const meta=await sharp(bytes).metadata();
      assert(meta.width===256&&meta.height===256&&meta.hasAlpha);
      clip.frames[i].src='data:image/png;base64,'+bytes.toString('base64');
    }
    const dest=review+'/'+action;
    fs.mkdirSync(dest,{recursive:true});
    game[action]=[];
    for(const mode of ['Desktop','Mobile']){
      const files=clip.frames.map((_,i)=>shots+'/Zombie-'+mode+'-'+String(start+i).padStart(2,'0')+'.png');
      if(!files.every(file=>fs.existsSync(file)))continue;
      const ims=await Promise.all(files.map(p=>sharp(p).resize(672,378).png().toBuffer()));
      let end=0;
      const delay=clip.durationMs.map(n=>{const prev=end;end+=n;return 10*(Math.round(end/10)-Math.round(prev/10))});
      const name='ue-'+mode+'.gif';
      await sharp(ims,{join:{animated:true}}).gif({delay,loop:0,dither:0,keepDuplicateFrames:true}).toFile(dest+'/'+name);
      game[action].push(action+'/'+name);
    }
    start+=clip.frames.length;
  }
  const page=fs.readFileSync(__dirname+'/zombie_review.html','utf8').replace('__CLIPS__',JSON.stringify(actions)).replace('__REAL__',JSON.stringify(game));
  fs.writeFileSync(review+'/index.html',page);
  console.log('Validated and indexed',start,'game sprites',game);
})();
