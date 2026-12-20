// node Tools/death_knight_fx.cjs [--check]
// Original spell art in the same atlas as the battle sprites. The smoke tiles are
// successive samples of one periodic field, not independent random billboards.
const fs = require('node:fs'), path = require('node:path');
const sharp = require(require.resolve('sharp', {paths:[__dirname, path.join(__dirname,'card_art')]}));
const dir = path.join(__dirname,'../Content/B/battleunits/death_knight/effect');
const check = process.argv.includes('--check');
const side = 160, cols = 6, frames = 30;
const half = `
  <path fill="#291e29" d="M128 26Q68 19 43 67Q24 98 44 142L34 148L48 172L79 186L86 215L109 225L129 220Z"/>
  <path fill="#827079" d="M128 28Q75 21 48 68L44 82L52 74L45 94L56 123L42 147L52 166L84 180L91 200L128 202Z"/>
  <path fill="#cfbda6" d="M128 29Q78 22 51 73L72 103L93 109L128 132Z"/>
  <path fill="#f8e8cb" d="M126 34Q87 31 68 58L67 73L84 88L78 69L96 52L114 48Z"/>
  <path fill="#554551" d="M49 89Q78 92 95 114L119 126L113 152L85 170L51 152L60 129Z"/>
  <path fill="#120811" d="M53 99Q80 106 92 120L119 130L113 153Q93 171 68 149L64 135L57 130Z"/>
  <path fill="#fff1d0" d="M51 79L85 100L117 121L111 130L84 113L62 106Z"/>
  <path fill="#a8968f" d="M52 87L69 102L99 114L119 123L113 133L87 119L54 107Z"/>
  <path fill="#f5d8b8" d="M47 139L68 159L86 164L70 171L50 161Z"/>
  <path fill="#ac968b" d="M87 166L111 154L122 140L129 140L128 183L93 184L82 173Z"/>
  <path fill="#e7d2ae" d="M117 137L109 162L92 174L102 177L127 165L128 125Z"/>
  <path fill="#130910" d="M124 151L111 171L118 177L127 174L129 164L128 151Z"/>
  <path fill="#503945" d="M84 175L106 181L128 178L129 191L90 196Z"/>
  <path fill="#f3d4a7" d="M86 175L98 181L98 210L91 205Z"/>
  <path fill="#cfbda6" d="M101 181L112 183L109 209L102 205ZM115 183L126 181L126 214L115 209Z"/>
  <path fill="#fff0d8" d="M89 180L95 183L95 197ZM103 185L109 186L106 197ZM116 186L123 185L122 201L116 198Z"/>
  <path fill="#fc1a13" filter="url(#blur)" d="M57 108L120 134L107 158L76 151Z"/>
  <path fill="#ec0008" d="M59 110Q78 124 115 134Q93 165 68 137Z"/>
  <path fill="#ff5024" d="M65 118L112 136Q89 153 75 137Z"/>
  <path fill="#fff8b6" d="M73 123L107 136Q84 144 73 123Z"/>
  <path fill="#381926" d="M57 59L71 73L64 74L81 96L74 77L82 77L64 53Z"/>
  <path fill="#8a6560" d="M107 93L114 98L116 89L127 107L129 126L113 110Z"/>
`;
function skull(){
  const svg=`<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256" viewBox="0 0 256 256">
    <defs><filter id="blur" x="-100%" y="-100%" width="300%" height="300%"><feGaussianBlur stdDeviation="9"/></filter></defs>
    <path fill="#130d18" stroke="#130d18" stroke-width="11" stroke-linejoin="round"
      d="M128 24Q67 17 40 68Q24 91 42 134L31 148L46 175L78 188L85 216L113 225L128 219L146 225L171 216L178 188L210 175L225 148L214 134Q232 91 216 68Q189 17 128 24Z"/>
    ${half}<g transform="translate(256 0) scale(-1 1)">${half}</g>
    <path fill="#36202b" d="M122 22L139 48L126 60L148 85L130 78L125 111L118 68L104 62L125 44L113 24Z"/>
    <path fill="#c72324" d="M121 25L133 48L120 60L128 69L124 88L121 67L112 62L128 47Z"/>
    <path fill="#f9dcba" d="M138 52L144 43L159 47L152 49L167 64L147 55L137 65Z"/>
    <path fill="#20101b" d="M127 183L132 181L129 211L126 214Z"/>
  </svg>`;
  return sharp(Buffer.from(svg));
}

// Advect the field vertically. Six grid cells of travel give a seamless cycle.
function smoke() {
  const pixels=Buffer.alloc(side*side*frames*4);
  const tau=Math.PI*2, clamp=v=>Math.min(1,Math.max(0,v)), smooth=t=>(t=clamp(t),t*t*(3-2*t));
  const mix=(a,b,t)=>a+(b-a)*t;
  let seed=3056;
  const values=Array.from({length:64*64},()=>((seed=Math.imul(1664525,seed)+1013904223)>>>0)/2147483648-1);
  function noise(x,y,n) {
    const a=Math.floor(x), b=Math.floor(y), f=smooth(x-a), g=smooth(y-b);
    const row=j=>mix(values[(a&63)+64*((j%n+n)%n)],values[((a+1)&63)+64*((j%n+n)%n)],f);
    return mix(row(b),row(b+1),g);
  }
  for(let frame=0;frame<frames;frame++) {
    const t=frame/frames;
    for(let j=0;j<side;j++) for(let i=0;i<side;i++) {
      const x=2*(i+.5)/side-1,y=2*(j+.5)/side-1;
      const u=3*x+.73*noise(2*x,2*y+t*4,4)+.25*Math.sin(t*tau+y*4);
      const v=3*y+t*6+.87*noise(2*x+13,2*y+t*4,4);
      const a=u+.72*noise(u+5,v,6), b=v+.66*noise(u+19,v,6);
      const flux=.65*noise(a,b,6)+.32*noise(2*a,2*b,12)+.15*noise(4*a,4*b,24)+.07*noise(8*a,8*b,48);
      const radius=Math.sqrt(x*x+y*y);
      const mask=smooth((1-radius)*4.5)*smooth((1.04-radius+flux*.55)*1.9);
      const density=mask*smooth(.73+flux*.93);
      const ash=clamp(.42+flux+.19*noise(u*4,v*4,24));
      const p=4*((Math.floor(frame/cols)*side+j)*cols*side+(frame%cols)*side+i);
      pixels[p]=pixels[p+1]=pixels[p+2]=Math.round(32+ash*56);
      pixels[p+3]=Math.round(density*255);
    }
  }
  return sharp(pixels,{raw:{width:side*cols,height:side*frames/cols,channels:4}});
}

// The runes are separate from the rings so they stay upright as they orbit on the ground.
// Keep the original palette pass for the caster art and the eight orbiting glyphs.
// Changing the colours in the ally strip must not requantize the rest of the sheet.
const indexed={compressionLevel:9,palette:true,colours:256,dither:0};
function darkAura(){
  const marks=[
    'M7 9L16 4L25 9L16 16L7 9M16 16V28M10 23L16 19L22 23',
    'M7 5L16 12L25 5M16 12V28M8 15L16 21L24 15',
    'M10 28V5L23 12L10 19M10 19L23 26',
    'M7 14L16 5L25 14L16 23L7 14M16 5V12M16 23V28',
    'M6 26L16 6L26 26M10 19H22M16 20V28',
    'M8 5V18L16 26L24 18V5M8 5L16 12L24 5M16 12V26',
    'M22 5L9 13L22 20L10 27M16 5V27',
    'M6 9L16 17L26 9M16 17V28M11 7L16 3L21 7'
  ];
  const gems=Array.from({length:8},(_,i)=>{
    const a=Math.PI*(i+.5)/4;
    return `<path transform="translate(${128+108*Math.cos(a)},${56+44*Math.sin(a)}) rotate(${i*45+22.5})" d="M-3 0L0 -3L6 0L0 3Z" fill="#f5c6ff" stroke="#4c146e" stroke-width="1.5"/>`;
  }).join('');
  const svg=`<svg xmlns="http://www.w3.org/2000/svg" width="256" height="256">
    <defs>
      <radialGradient id="haze">
        <stop stop-color="#180b36" stop-opacity=".12"/><stop offset=".62" stop-color="#38125d" stop-opacity=".5"/>
        <stop offset=".77" stop-color="#b349ff" stop-opacity=".85"/><stop offset="1" stop-color="#7622df" stop-opacity="0"/>
      </radialGradient>
      <linearGradient id="amethyst" x1="0" y1="0" x2="0" y2="1">
        <stop stop-color="#bd65ff"/><stop offset=".5" stop-color="#4c1371"/><stop offset="1" stop-color="#e29aff"/>
      </linearGradient>
      <g id="band" fill="none">
        <ellipse rx="124" ry="55" fill="url(#haze)"/>
        <ellipse rx="110" ry="46" stroke="#1c062d" stroke-width="8"/>
        <ellipse rx="111" ry="46" stroke="url(#amethyst)" stroke-width="3"/>
        <path fill="#180627" fill-opacity=".95" fill-rule="evenodd" d="M-106 0a106 43 0 1 0 212 0a106 43 0 1 0 -212 0M-76 0a76 22 0 1 0 152 0a76 22 0 1 0 -152 0"/>
        <ellipse rx="76" ry="22" stroke="#c878ff" stroke-width="2.6"/>
        <ellipse rx="66" ry="17" stroke="#9735de" stroke-width="2.5" stroke-dasharray="16 6"/>
      </g>
      <g id="spur" stroke="#20062c" stroke-linejoin="round">
        <path d="M104 0L119 -17L116 -6L126 0L116 6L119 17Z" stroke-width="2.5" fill="url(#amethyst)"/>
        <path d="M107 0L114 -5L122 0L114 5Z" fill="#f8c5ff" stroke-width="1.5"/>
      </g>
    </defs>
    <g transform="translate(128 56)">
      <use href="#band"/><use href="#spur"/><use href="#spur" transform="scale(-1 1)"/>
      <path d="M-48 43L0 49L48 43L0 54Z M-48 -43L0 -49L48 -43L0 -54Z" fill="#e6a1ff" stroke="#370746" stroke-width="2"/>
    </g>
    ${gems}
    <g transform="translate(96 156) scale(.75 .75)"><use href="#band"/></g>
    ${marks.map((d,i)=>`<path transform="translate(${i*32} 224)" d="${d}" fill="none" stroke="white" stroke-width="4.3" stroke-linejoin="round"/>`).join('')}
  </svg>`;
  return sharp(Buffer.from(svg));
}

// Pack the independently drawn ally ring into the reserved 192x88 strip.
async function auraSheet(){
  const ally=`<svg xmlns="http://www.w3.org/2000/svg" width="192" height="88">
    <defs>
      <radialGradient id="allyGlow">
        <stop stop-color="#7022db" stop-opacity="0"/>
        <stop offset=".58" stop-color="#7925ea" stop-opacity=".08"/>
        <stop offset=".76" stop-color="#8f2bff" stop-opacity=".49"/>
        <stop offset=".82" stop-color="#ab47ff" stop-opacity=".96"/>
        <stop offset=".87" stop-color="#b464ff"/>
        <stop offset=".93" stop-color="#6f18c2" stop-opacity=".38"/>
        <stop offset="1" stop-color="#5410ab" stop-opacity="0"/>
      </radialGradient>
    </defs>
    <ellipse cx="96" cy="44" rx="95" ry="43" fill="url(#allyGlow)"/>
    <ellipse cx="96" cy="44" rx="81" ry="36.5" fill="none" stroke="#e7aeff" stroke-width="3.6"/>
  </svg>`;
  const atlas=await sharp(await darkAura().png(indexed).toBuffer()).ensureAlpha().raw().toBuffer();
  const ring=await sharp(Buffer.from(ally)).ensureAlpha().raw().toBuffer();
  for(let y=0;y<88;y++)ring.copy(atlas,(112+y)*256*4,y*192*4,(y+1)*192*4);
  return sharp(atlas,{raw:{width:256,height:256,channels:4}});
}

async function emit(name,art,options=indexed){
  const file=path.join(dir,name+'.png');
  const data=await art.png(options).toBuffer();
  if(check){
    if(!fs.readFileSync(file).equals(data)) throw Error('Rebuild '+file);
  }else fs.writeFileSync(file,data);
  console.log(name,data.length);
}
(async()=>{
  await emit('dark_aura',await auraSheet(),{compressionLevel:9});
  await emit('fear_skull',skull());
  await emit('black_mist',smoke());
})();
