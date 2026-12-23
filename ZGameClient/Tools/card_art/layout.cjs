// Frame registration and contact points in 256px artwork coordinates. Only
// animated parts may move. Neither the camera nor the broad shadow bobs.
const fs=require('node:fs'), path=require('node:path'), assert=require('node:assert/strict');
const sharp=require('sharp'), B=path.resolve(__dirname,'../../Content/B'), root=B+'/card_hd';
const {units,neutralUnits=[]}=require(B+'/config/Landscape.json');
const catalog={};
async function measure(id,form){
  const boxes=[],rows=[];
  for(let n=1;n<=form.clips.idle.length;n++) {
    const file=root+'/'+id+'/'+n+'.png';
    const {data,info}=await sharp(file).raw().toBuffer({resolveWithObject:true});
    assert.deepEqual([info.width,info.height,info.channels],[256,256,4],file);
    const yMax=Array(256).fill(-1);
    let l=256,r=0,t=256,b=0;
    for(let i=0;i<65536;i++){
      if(data[i*4+3]<128)continue;
      const x=i%256,y=i>>8;
      l=Math.min(l,x);r=Math.max(r,x+1);t=Math.min(t,y);b=Math.max(b,y+1);
      yMax[x]=y+1;
    }
    assert(l>5&&r<251&&t>5&&b<251&&l<r&&t<b,file);
    boxes.push([l,t,r,b]);rows.push(yMax);
  }
  const [left,top,right,bottom]=[0,1,2,3].map(k=>(k<2?Math.min:Math.max)(...boxes.map(b=>b[k])));
  const cx=(left+right)/2;
  const mounted=['knight','knight_v2','death_knight','death_knight_v2'].includes(form.dir);
  const mage=form.dir==='archmage'||form.dir==='archmage_v2';
  const angel=form.dir==='angel'||form.dir==='angel_v2';
  const yomi=form.dir==='oni_samurai_v2';
  const contacts=[];
  // A floating robe may start entirely above the contact band. Use the
  // deepest pose for the shadow, keeping one baseline for the whole clip.
  // The lowest six pixels isolate the staff tip and both soles below the cape.
  const inset=mounted?27:mage?6:15;
  let y=form.flying && boxes[0][3]<bottom-inset ? rows[boxes.findIndex(box=>box[3]===bottom)] : rows[0];
  // Yomi's cape sweeps past the soles. Only the boots stay at ground level throughout idle.
  if(yomi)y=rows[0].map((_,x)=>Math.min(...rows.map(row=>row[x])));
  // The sword tip between the boots moves below the soles. Exclude it and
  // the lower pair of seraph wings from both the baseline and shadow width.
  const footColumns=y.map((_,x)=>x).filter(x=>!angel||(x>=75&&x<120)||(x>=143&&x<190));
  const floor=angel||yomi?Math.max(...footColumns.map(x=>y[x])):bottom;
  const columns=footColumns.filter(x=>y[x]>=floor-inset);
  assert(columns.length>0);
  if(mounted||mage) {
    for(let i=0;i<columns.length;) {
      const start=columns[i];
      while(++i<columns.length && columns[i]===columns[i-1]+1){}
      const end=columns[i-1]+1;
      if(end-start>=8)contacts.push([(start+end)/2-cx,Math.max(...y.slice(start,end))-floor,end-start]);
    }
    console.log(form.dir,'contacts',contacts);
    assert.equal(contacts.length,mounted?4:3,form.dir);
  }
  catalog[form.dir]={path:'card_hd/'+id,frames:boxes.length,width:right-left,height:bottom-top,
    center:cx,baseline:floor,overhang:bottom-floor,footX:(columns[0]+columns.at(-1)+1)/2-cx,
    footWidth:columns.at(-1)+1-columns[0],contacts};
}
(async()=>{
  for(const unit of [...units,...neutralUnits]){
    await measure(unit.id,unit);
    if(unit.advPortrait)await measure(unit.id+'_v2',unit.advPortrait);
  }
  const file=root+'/layout.json', json=JSON.stringify(catalog,null,2)+'\n';
  if(process.argv.includes('--check'))assert.equal(fs.readFileSync(file,'utf8'),json,file);
  else fs.writeFileSync(file,json);
  console.log(Object.keys(catalog).length,'forms',Object.values(catalog).reduce((sum,c)=>sum+c.frames,0),'frames');
})();
