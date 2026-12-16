// Only moving cels get extra samples. Clamp to local luma extrema to avoid
// halos and leave alpha, painted highlights and transparent margins intact.
const runDensity = 3;
function clarifyRun(rgba, side) {
  const original=Buffer.from(rgba);
  const y=p=>(original[p]*54+original[p+1]*183+original[p+2]*19)/256;
  const stride=side*4;
  for(let p=stride+4;p<original.length-stride-4;p+=4){
    if(original[p+3]<128)continue;
    const center=y(p);
    let low=center, high=center, weighted=0, weight=0;
    for(let row=-1;row<=1;row++)for(let col=-1;col<=1;col++){
      if(!row&&!col)continue;
      const i=p+row*stride+col*4, a=original[i+3];
      if(a<128)continue;
      const v=y(i), w=(row&&col?1:2)*a;
      weighted+=v*w;weight+=w;
      low=Math.min(low,v);high=Math.max(high,v);
    }
    if(!weight || high-low<12)continue;
    const boost=Math.max(low-center,-16,Math.min(high-center,16,(center-weighted/weight)*.55));
    for(let i=p;i<p+3;i++)rgba[i]=Math.min(255,Math.max(0,Math.round(original[i]+boost)));
  }
}
module.exports={runDensity,clarifyRun};
