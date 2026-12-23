// Bake the looping Ghost Mask and Yomi plumes, plus a single puff for departing clones.
// node Tools/oni_aura.cjs [--check]  (same sharp dependency as export_battle_137)
const path = require('node:path'), fs = require('node:fs');
const sharp = require(require.resolve('sharp', {paths:[__dirname, path.join(__dirname,'card_art')]}));
const root = path.join(__dirname, '../Content/B/battleunits');
function simulate(effect) {
  const mark=effect==='yomi_fire', smoke=effect==='clone_smoke';
  const target = path.join(root, effect==='mask_aura' ? 'oni_samurai_v2' : 'oni_samurai','effect',effect+'.png');
  const w=224, h=256, cols=smoke?5:9, frames=smoke?20:36, substeps=2, period=frames*substeps, turn=2*Math.PI;
  const field = () => new Float32Array(w*h);
  const width=smoke||mark?192:w, height=smoke?208:mark?160:h;
  const atlas=Buffer.alloc(width*height*frames*4);
  const clamp = v => Math.max(0,Math.min(1,v));
  const curve = v => (v=clamp(v), v*v*(3-2*v));
  const gauss = v => Math.exp(-v*v);
  let seed=smoke?3049:mark?111:3050;
  const rand=()=>((seed=(Math.imul(seed,1664525)+1013904223)>>>0)/4294967296);
  const vortices=Array.from({length:155},(_,i)=>({
    x: (rand()-.5)*152, life:rand(), laps:1+(i%3===0), radius:3+rand()**2*20,
    spin:(i%2?1:-1)*(.7+rand()*1.28), angle:rand()*turn
  }));
  const jets=Array.from({length:mark?34:25},(_,i)=>({
    x:(i%2?1:-1)*(mark?22+rand()*35:9+rand()*45), y:8+rand()*(mark?15:38),
    radius:3+rand()*(mark?7:9), phase:turn*rand(), cycles:1+(i%4)
  }));
  const u=field(),v=field(),fuel=field(),heat=field(),burnt=field(),next=field(),fresh=field();
  function sample(a,x,y){
    if(x<0 || y<0 || x>=w-1 || y>=h-1)return 0;
    const ix=x|0,iy=y|0,k=iy*w+ix,fx=x-ix,fy=y-iy;
    return (a[k]*(1-fx)+a[k+1]*fx)*(1-fy)+(a[k+w]*(1-fx)+a[k+w+1]*fx)*fy;
  }
  function disk(x,y,r,fun){
    const limit=2.2*r, x0=Math.max(1,Math.floor(x-limit)),x1=Math.min(w-2,x+limit);
    for(let j=Math.max(1,Math.floor(y-limit));j<=Math.min(h-2,y+limit);j++)
      for(let i=x0;i<=x1;i++){
        const a=(i-x)/r,b=(j-y)/r;
        fun(j*w+i,a,b,Math.exp(-a*a-b*b));
      }
  }
  function step(t){
    const angle=turn*t;
    u.fill(0);v.fill(0);fresh.fill(0);
    // Curl of translating Gaussian stream functions. Each vortex fades in and out
    // at the ends of its own trajectory. Gas is transported, never displaced as a strip.
    for(const q of vortices){
      const f=(q.life+t*q.laps)%1, y=-23+305*f;
      const x=w*.5+q.x*(1-.25*f)+11*Math.sin(f*6+q.angle);
      const spin=q.spin*(smoke ? 1.65 : mark ? 1.17 : 1)*Math.min(1,6*f,6-6*f);
      disk(x,y,q.radius,(k,a,b,g)=>{u[k]+=b*spin*g*2.45; v[k]-=a*spin*g*2.45;});
    }
    if(smoke){
      // A short burst around the torso, then advection alone lifts the detached cloud.
      const impulse=1-curve(t/.21);
      if(impulse>0) for(let n=0;n<14;n++){
        const theta=n*2.4, r=12+n%5*4+85*t;
        disk(w*.5+Math.cos(theta)*r,64+Math.sin(theta)*r*1.18,8+(n*7)%13,
          (k,a,b,g)=>fresh[k]+=.19*impulse*g);
      }
    } else for(const q of jets){
      const f=q.phase+angle*q.cycles;
      const rate=.004+(mark ? .185 : .28)*curve(.5+.5*Math.cos(f))**2;
      disk(w*.5+q.x+6*Math.sin(f),q.y+5*Math.cos(f),q.radius,(k,a,b,g)=>fresh[k]+=rate*g);
    }
    for(let j=1;j<h-1;j++)for(let i=1;i<w-1;i++){
      const k=j*w+i,x=i-w*.5;
      if(smoke){
        const push=.055*(1-curve(t/.39));
        const px=i-u[k]-x*push-1.2*Math.sin(t*5+j*.03);
        const py=j-v[k]-(j-65)*push-1.25-t*1.65;
        next[k]=Math.min(2.6,sample(fuel,px,py)*.958+fresh[k]);
        continue;
      }
      const drift=x*(.018*Math.exp(-j/48)-.003) + .27*Math.cos(angle-j*.024);
      const vy=(mark?2.45:3.2)+.005*j+Math.min(1.1,fuel[k]*.75)+v[k];
      const px=i-drift-u[k],py=j-Math.max(.1,vy);
      const rate=fresh[k]+(mark ? .046*gauss(x/57)*gauss((j-12)/6):.055*gauss(x/48)*gauss((j-12)/9));
      const carried=sample(fuel,px,py)*.977;
      next[k]=Math.min(2.4,carried+rate);
      burnt[k]=Math.min(1.8,sample(heat,px,py)*.946+rate);
    }
    fuel.set(next); heat.set(burnt);
  }
  function bake(frame) {
    const left=(frame%cols)*width, top=Math.floor(frame/cols)*height;
    const dx=(w-width)/2;
    for(let j=2;j<height-2;j++)for(let i=dx+2;i<w-dx-2;i++){
      const k=j*w+i, x=i-w*.5;
      const a=curve((j-3)/17)*curve((height-3-j)/68)*curve((width*.5-Math.abs(x)-3)/32);
      const taper=gauss(x/(76-.14*j));
      // Two smaller, faster eddy scales break up the incandescent edges.
      const fine=sample(fuel,21+Math.abs((i*2.1+17)%364-182),j*.86+21);
      const filament=sample(fuel,23+Math.abs((i*3.3+33)%356-178),j*.74+29);
      // Leave a window through the middle of a victim: fire wraps the flanks and
      // converges below the knees instead of hiding the weapon, chest or face.
      const banks=mark ? (.18+.82*curve((Math.abs(x)-10)/32))*(1-gauss(x/38)*curve((j-18)/56)) : 1;
      const d=(fuel[k]*.74+heat[k]*.15)*a*taper*(.67+.33*fine+.18*filament)*banks;
      // Resolve small hot folds at fuel/air boundaries. Cooler outer smoke is violet,
      // while the incandescent interior fades through pink to near white.
      const slope=Math.hypot(fuel[k+2]-fuel[k-2],fuel[k+2*w]-fuel[k-2*w]);
      const edge=clamp(slope*1.62)*a;
      const burn=1-Math.exp(-3.6*d), hot=1-Math.exp(-.92*d*d-1.65*d*edge);
      const alpha=1-Math.exp(-2.8*d);
      const id=((top+height-1-j)*width*cols+left+i-dx)*4;
      if(smoke){
        const time=frame/(frames-1);
        const shade=clamp(.14+.33*edge+.18*burn+.45*gauss((j-122)/37)+.14*filament);
        const glint=gauss((time-.15)/.17)*burn;
        const opacity=.84*(1-Math.exp(-2.6*d))*(1-curve((time-.28)/.72));
        if(opacity<.004) continue;
        atlas[id]=12+119*shade+49*glint;
        atlas[id+1]=9+102*shade+11*glint;
        atlas[id+2]=26+138*shade+77*glint;
        atlas[id+3]=Math.round(255*opacity);
        continue;
      }
      if(mark){
        const rim=1-Math.exp(-1.33*edge-.72*hot*hot);
        atlas[id]=Math.min(255,18+65*burn+164*rim);
        atlas[id+1]=Math.min(255,2+7*burn+152*rim**2);
        atlas[id+2]=Math.min(255,42+154*burn+89*rim);
        atlas[id+3]=Math.round(255*(1-Math.exp(-4.1*d)));
        continue;
      }
      if(alpha<.004)continue;
      atlas[id]=Math.min(255,47+82*burn+126*hot);
      atlas[id+1]=Math.min(255,7+17*burn+198*hot**1.5);
      atlas[id+2]=Math.min(255,84+180*burn+47*hot);
      atlas[id+3]=Math.round(255*alpha);
    }
  }
  // Only the sustained effects need to reach a limit cycle.
  const warmup=smoke?0:period*3;
  for(let n=0;n<warmup+period;n++){
    step(n%period/period);
    if(n>=warmup && n%substeps===0)bake((n-warmup)/substeps);
  }
  return {atlas,width:width*cols,height:height*frames/cols,target};
}

(async()=>{
  for(const effect of ['clone_smoke','mask_aura','yomi_fire']){
    const {atlas,width,height,target}=simulate(effect);
    const data=await sharp(atlas,{raw:{width,height,channels:4}}).png({compressionLevel:9}).toBuffer();
    if(process.argv.includes('--check')){
      if(!data.equals(fs.readFileSync(target)))throw Error('Stale '+target);
    } else if(!fs.existsSync(target) || !data.equals(fs.readFileSync(target))) fs.writeFileSync(target,data);
    console.log(target,data.length);
  }
})().catch(e=>{console.error(e);process.exitCode=1});
