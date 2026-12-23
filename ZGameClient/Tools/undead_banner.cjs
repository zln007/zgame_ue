// node Tools/undead_banner.cjs [--check]
// Continuous fabric under both clasps. The first 64 pixels are rigid in the banner mesh.
const fs = require('node:fs');
const path = require('node:path');
const sharp = require(require.resolve('sharp', {paths: [__dirname, path.join(__dirname, 'card_art')]}));
const dir = path.join(__dirname, '../Content/B/battleunits/death_knight/effect');
const ink = '#190f22', bone = '#fff0c9';
const mirror = shape => shape + '<g transform="scale(-1 1)">' + shape + '</g>';
const ruby = `<path fill="#54062b" stroke="${ink}" stroke-width="4" d="M0 14L10 33L0 47L-10 33Z"/>
  <path fill="#ff1038" d="M0 17L7 33L0 42L-7 33Z"/><path fill="#ffe997" d="M0 19L2 32L-5 34Z"/>`;
const pole = `<g transform="translate(32 0)" stroke-linejoin="round">
  <path fill="#393044" stroke="${ink}" stroke-width="5" d="M-7 46H7L6 230L0 249L-6 230Z"/>
  <path fill="#ada0ad" d="M-4 52H0L-1 236L-4 223Z"/>
  ${[65,161].map(y=>`<g transform="translate(0 ${y})">
    <path fill="#995528" stroke="${ink}" stroke-width="4" d="M0 -5L18 -9L23 -2L18 5L0 8Z"/>
    <path fill="#ffd676" d="M5 -3L17 -7L19 -3L7 2Z"/><circle cx="16" cy="0" r="3" fill="${ink}"/></g>`).join('')}
  ${[65,161,201].map(y=>`<g transform="translate(0 ${y})">
    <path d="M-11 -6L0 -3L11 -6L9 7L0 11L-9 7Z" fill="#96512e" stroke="${ink}" stroke-width="4"/>
    <path d="M-9 -4L0 -1L9 -4L7 0L-1 5L-8 2Z" fill="#ffd878"/></g>`).join('')}
  ${mirror(`<path fill="#50425b" stroke="${ink}" stroke-width="4" d="M0 4L12 26L16 36L29 23L24 46L0 60Z"/>
    <path fill="#c4bcc9" d="M0 6L10 28L3 24ZM12 41L26 29L21 42L8 51Z"/>`)}
  ${ruby}
</g>`;
const skull = `<g transform="translate(78 68) rotate(-5)" stroke-linejoin="round">
  ${mirror(`<path d="M11 -24Q48 -19 55 -45Q60 -12 30 2L16 2Z" fill="#baa0a1" stroke="${ink}" stroke-width="6"/>
    <path d="M24 -20Q48 -19 54 -38Q51 -18 29 -10Z" fill="${bone}"/>`)}
  <path d="M-31 -11Q-31 -34 0 -35Q31 -34 31 -11L27 6L32 15L17 21L14 35L0 39L-14 35L-17 21L-32 15L-27 6Z"
    fill="#ae8b8b" stroke="${ink}" stroke-width="7"/>
  <path d="M-28 -13Q-26 -30 0 -32Q24 -32 28 -15L17 6L21 15L10 20L9 32L0 35L-12 32L-12 19L-26 12L-21 3Z" fill="${bone}"/>
  <path d="M-6 37V24M6 37V24" stroke="${ink}" stroke-width="5"/>
  <path d="M0 6L6 18L0 16L-6 18ZM0 -30L7 -21L0 -10L-7 -21Z" fill="${ink}"/>
  <path fill="#fa1438" d="M0 -27L4 -21L0 -15L-4 -21Z"/>
  ${mirror(`<path fill="${ink}" d="M2 -1L27 -13L25 5L17 12L7 10Z"/>
    <path fill="#ff0033" d="M5 0L24 -8Q22 11 11 6Z"/><path fill="#ffcf7a" d="M8 0L21 -5Q17 5 8 0Z"/>`)}
</g>`;
const cloth = `<g transform="translate(33 42)" stroke-linejoin="round">
  <path d="M4 17Q44 1 93 15Q140 29 188 4L170 37L142 47L182 42L161 71L140 78L157 80L136 101L167 93L180 134Q150 125 124 140L107 117L110 151L87 137L68 109L69 129Q39 119 4 131Z"
    fill="#560a2d" stroke="${ink}" stroke-width="7"/>
  <path fill="#a50930" d="M7 19Q45 5 94 19Q135 31 178 13L157 36L125 48L169 49L146 69L126 80L138 84L119 106L155 100L169 126L124 130L98 99L101 133L63 101L62 119Q38 108 7 122Z"/>
  <path fill="#dc1835" d="M16 28Q51 9 92 25L114 33L100 54L107 85L95 112L63 100L28 104L10 111Q25 61 16 28Z"/>
  <path fill="#430e2a" d="M6 22L27 17L16 56L8 111ZM98 23L134 32L114 51L126 88L109 72L112 110L92 84L102 48ZM137 107L152 105L161 118Z"/>
  <path d="M6 19Q44 3 93 18Q137 31 181 10L172 21Q141 40 94 26Q48 12 6 29Z" fill="#ff5970"/>
  <path d="M5 116L27 109L47 111L8 126ZM126 124L135 110L170 127L143 121L133 131Z" fill="#ef3845"/>
  ${skull}
</g>`;
const marks = [
  'M-12 -14L0 1L12 -14M0 -18V17M-9 6L0 16L9 6',
  'M-13 -13L12 13M13 -13L-12 13M0 -17V17',
  'M0 -19L12 -4L0 7L-12 -4ZM0 7V18M-10 14H10',
  'M-10 15V-15L10 0L-10 9M7 -17V17',
  'M-11 -13V6L0 16L11 6V-13L0 -3ZM0 -3V9',
  'M-12 7L0 -17L13 7H-12M0 7V17'
];
const orbit = (count, element) => Array.from({length:count}, (_,i) =>
  `<g transform="rotate(${i*360/count})">${element(i)}</g>`).join('');
function circle() {
  const lines = `<circle r="288" stroke-width="5"/><circle r="231" stroke-width="4"/>
    <circle r="218" stroke-width="4" stroke-dasharray="45 12.07"/>
    ${orbit(24, i=>i%4===0?'':`<path transform="translate(0 -260)" d="${marks[(i+Math.floor(i/4))%6]}" stroke-width="7"/>`)}
    ${orbit(6, ()=>`<path d="M0 -202L168 97L-168 97Z" stroke-width="3" opacity=".52"/>
      <path d="M0 -211L17 -186L0 -157L-17 -186ZM0 -185V-132" stroke-width="5"/>`)}
    <circle r="110" stroke-width="4"/><circle r="57" stroke-width="7" stroke-dasharray="23 7"/>`;
  return `<g transform="translate(320 320)" stroke-linejoin="round" fill="none">
    <defs><radialGradient id="pool">
      <stop stop-color="#ff1026" stop-opacity=".8"/><stop offset=".25" stop-color="#920017" stop-opacity=".3"/>
      <stop offset=".71" stop-color="#4a001b" stop-opacity=".32"/><stop offset=".82" stop-color="#ff0022" stop-opacity=".78"/>
      <stop offset=".91" stop-color="#e30018" stop-opacity=".8"/><stop offset="1" stop-color="#ff001d" stop-opacity="0"/>
    </radialGradient><filter id="blur" x="-12%" y="-12%" width="124%" height="124%"><feGaussianBlur stdDeviation="5"/></filter></defs>
    <circle r="318" fill="url(#pool)"/>
    <circle r="260" stroke="#430321" stroke-width="55" opacity=".92"/>
    <g stroke="#ff001b" filter="url(#blur)">${lines}</g>
    <g stroke="#ff2331">${lines}</g>
    <circle r="293" stroke="#77071a" stroke-width="4"/>
    <circle r="286" stroke="#ff9582" stroke-width="2"/>
    ${orbit(6,()=>`<path d="M0 -313L14 -284L41 -275L15 -252L0 -213L-15 -252L-41 -275L-14 -284Z"
        fill="#3b011b" stroke="#f81631" stroke-width="5"/>
      <path d="M0 -299L12 -270L0 -235L-12 -270Z" fill="#ff1f3a"/>
      <path d="M0 -290L6 -270L0 -251L-6 -270Z" fill="#ffe4ba"/>
      <path d="M-22 -263L-31 -245L-17 -250ZM22 -263L31 -245L17 -250Z" fill="#ff7464"/>`)}
  </g>`;
}
async function bake(name, size, content) {
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="${size}" height="${size}">${content}</svg>`;
  const file = path.join(dir, name+'.png');
  const data = await sharp(Buffer.from(svg)).png({palette:true,colours:256,dither:0,compressionLevel:9}).toBuffer();
  if (process.argv.includes('--check')) {
    if (!data.equals(fs.readFileSync(file))) throw Error('Rebuild '+file);
  } else fs.writeFileSync(file, data);
  console.log(name, data.length, 'bytes');
}
Promise.all([bake('undead_banner',256,cloth+pole),bake('undead_seal',640,circle())]);
