// White-backed takes for prepare_necromancer_frames.cjs --lord.
// Anchors are fixed per take. Idle uses the same 800 px gate as the base mage.
// The resting eye spacing is 76 / 53 / 44 / 41 px respectively.
const assert=require('node:assert/strict');
const skill='skill/skill1';
const takes={
  idle:{anchor:[422,666],ppu:14.25,window:[43,89],ids:[43,46,50,53,56,59,63,66,69,73,76,79,82,86]},
  run:{size:[438,500],gifMs:70,anchor:[232,469],ppu:9.95,window:[4,20],ids:[4,6,8,10,12,14,16,18]},
  attack:{size:[896,390],gifMs:70,anchor:[462,379],ppu:8.4,
    ids:[0,1,2,3,4,6,8,9,10,11,12,13,14,16],
    times:[105,80,70,65,45,45,45,35,35,35,35,40,40,45],release:5,
    metadata:{projectileRemoval:{range0:[3,14],cleanCrown0:9},muzzle:[704,180]}},
  // The raised flame needs six extra rows above the fallback pose.
  [skill]:{size:[348,584],gifMs:80,anchor:[186,463],ppu:7.9,raiseWindow:6,
    ids:[0,3,4,5,6,7,8,9,11,14,16,18,20,22,23,24,25,26,27,28,29],
    times:[80,55,55,55,55,50,50,50,50,55,50,50,45,40,40,40,35,35,35,35,40],release:10}
};

// Track the flames, not the moving tips of the loose purple sparks. The order
// is source frame, staff fire x/y, book fire x/y. Values are in GIF pixels.
const flames={
  0:[58,166,306,225],3:[55,155,308,218],4:[60,145,307,215],5:[62,136,306,209],
  6:[64,126,306,203],7:[70,104,307,186],8:[79,86,306,174],9:[83,73,305,169],
  11:[85,65,303,167],14:[86,59,303,163],16:[85,62,304,166],18:[82,64,305,169],
  20:[80,66,305,177],22:[79,80,304,185],23:[72,93,304,190],24:[69,104,305,195],
  25:[65,119,306,202],26:[62,129,306,206],27:[61,143,306,213],28:[57,155,305,220],29:[56,164,306,226]
};
function sockets(ratio){
  const {attack}=takes,cast=takes[skill];
  const round=v=>Math.round(v*100)/100;
  const point=(take,x,y)=>[round((x-take.anchor[0])/take.ppu/ratio),round((take.anchor[1]-y)/take.ppu/ratio)];
  assert.equal(attack.times.slice(0,attack.release-1).reduce((a,b)=>a+b),320);
  assert.equal(cast.times.slice(0,cast.release-1).reduce((a,b)=>a+b),500);
  assert.equal(cast.times.reduce((a,b)=>a+b),1000);
  return {muzzle:point(attack,...attack.metadata.muzzle),channel:cast.ids.map(n=>{
    const [x,y,u,v]=flames[n];
    return [...point(cast,x,y),...point(cast,u,v)];
  })};
}

// During the flash the skull is stationary. Frame 9 exposes both gold prongs.
// Keep their silhouette and the small pilot flame, discard the beam and spray.
function separateBolt(rgb,movie,n){
  const {w,h}=movie,clean=movie.frame(9);
  for(let y=0;y<h;y++)for(let x=570;x<w;x++){
    const p=(y*w+x)*3;
    let discard=false;
    if(n<=9){
      // Keep the violet sweep behind the staff on the last windup pose.
      const tip=n===3 ? x>=670 && y>=139 : x>=625;
      if(tip)clean.copy(rgb,p,p,p+3);
      discard=(n===3 && x>710) || (tip && (y<120 || y>245 || x>=709 ||
        (x>674 && y>142 && y<213 && x>699-0.024*(y-182)**2)));
    }else if(n===10){
      discard=(x>598 && y<75) || (x>627 && y<105) || (x>622 && y>226) ||
        (x>672 && (y>190 || x>696-0.019*(y-144)**2));
    }else if(n>=11 && n<=14)discard=x>=642;
    if(discard)rgb.fill(255,p,p+3);
  }
}

function key(movie,action,n){
  const {w,h}=movie,rgb=Buffer.from(movie.frame(n)),out=Buffer.alloc(w*h*4);
  if(action==='attack' && n>=3 && n<=14)separateBolt(rgb,movie,n);
  // Only unmix the backing at exposed edges. Bone, gold and the light yellow
  // heart of the flame are solid even when their value is close to the matte.
  const depth=new Uint8Array(w*h);
  for(let i=0;i<depth.length;i++){
    const p=i*3;
    depth[i]=255-Math.min(rgb[p],rgb[p+1],rgb[p+2]);
  }
  const steps=[-w-1,-w,-w+1,-1,1,w-1,w,w+1];
  for(let i=0;i<depth.length;i++){
    if(depth[i]<19)continue;
    let peak=depth[i],edge=false,support=0;
    for(const d of steps){
      const q=depth[i+d]||0;
      if(q<19)edge=true;
      if(q>60)support++;
      peak=Math.max(peak,q);
    }
    if(edge && (!support || peak<64))continue;
    // The MP4 includes a faint green wash on white outside the floating book.
    const wash=action==='idle' && i%w>565 && i/w<270 && depth[i]<86;
    const a=wash?depth[i]/120:edge?Math.min(1,depth[i]/peak):1;
    for(let c=0;c<3;c++)out[i*4+c]=Math.round(255-(255-rgb[i*3+c])/a);
    out[i*4+3]=Math.round(255*a);
  }
  return out;
}
module.exports={takes,key,sockets};
