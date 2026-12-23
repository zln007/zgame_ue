// node Tools/judgment_seal.cjs [--check]
// The upper square is the stationary seal. The strip below holds the beam, pans and gem flare.
const fs = require('node:fs');
const path = require('node:path');
const sharp = require(require.resolve('sharp', {paths: [__dirname, path.join(__dirname, 'card_art')]}));
const file = path.join(__dirname, '../Content/B/battleunits/scales_arbiter/effect/judgment.png');

const ink = '#10293b', gold = '#ffcf55', ivory = '#fff4af', jade = '#6bffe4';
const marks = [
  'M-11 -10L0 0L11 -10M0 0V12M-8 4L0 12L8 4',
  'M0 -12L10 0L0 12L-10 0ZM0 -12V12',
  'M-10 10V-7L0 1L10 -7V10M0 1V12',
  'M-11 -5H11M0 -13V12M-9 4L0 12L9 4',
  'M-10 -11L10 11M-10 11L10 -11M0 1V13',
  'M-10 8L0 -11L10 8M-10 8H10M0 2V13',
];

function orbit(element) {
  return Array.from({length: 12}, (_, i) => `<g transform="rotate(${30 * i})">${element(i)}</g>`).join('');
}

function pan(x, dark, light) {
  return `<g transform="translate(${x} 1032) scale(.96)">
    <path d="M-69 67L0 -91L69 67M0 -91V32" fill="none" stroke="${ink}" stroke-width="12"/>
    <path d="M-69 67L0 -91L69 67M0 -91V32" fill="none" stroke="${gold}" stroke-width="6"/>
    <path d="M0 -120L21 -93L0 -66L-21 -93Z" fill="${jade}" stroke="${ink}" stroke-width="8"/>
    <path d="M0 -117L17 -93L0 -69L-17 -93Z" fill="none" stroke="${gold}" stroke-width="6"/>
    <path d="M0 86L-49 34L-44 6L-19 -6L0 12L19 -6L44 6L49 34Z" fill="${dark}" stroke="${ink}" stroke-width="11"/>
    <path d="M0 68L-39 29L-36 12L-21 5L0 23L21 5L36 12L39 29Z" fill="${light}"/>
    <path d="M-40 30H39L0 68Z" fill="${dark}" opacity=".65"/>
    <path d="M-33 24L-23 10L-12 21Z" fill="#fffbdc"/>
    <path d="M-88 54Q0 78 88 54L60 95L19 108L0 132L-19 108L-60 95Z" fill="${ink}" stroke="${ink}" stroke-width="9"/>
    <path d="M-88 54Q0 78 88 54L63 82L18 101L0 128L-18 101L-63 82Z" fill="${gold}"/>
    <path d="M-62 75Q0 85 62 75L0 99Z" fill="#975227"/>
    <path d="M-79 58Q0 75 79 58L63 69Q0 80 -63 69Z" fill="${ivory}"/>
  </g>`;
}

const svg = `<svg xmlns="http://www.w3.org/2000/svg" width="896" height="1168"
  stroke-linejoin="round" stroke-linecap="round">
  <svg width="896" height="896" viewBox="-512 -512 1024 1024">
  <defs>
    <radialGradient id="panFade">
      <stop offset=".55" stop-color="#111"/>
      <stop offset="1" stop-color="#fff"/>
    </radialGradient>
    <mask id="behindPans" maskUnits="userSpaceOnUse" x="-512" y="-512" width="1024" height="1024">
      <rect x="-512" y="-512" width="1024" height="1024" fill="#fff"/>
      <ellipse cx="-189" cy="23" rx="107" ry="158" fill="url(#panFade)"/>
      <ellipse cx="189" cy="23" rx="107" ry="158" fill="url(#panFade)"/>
    </mask>
    <radialGradient id="wash">
      <stop offset=".26" stop-color="#10223d" stop-opacity="0"/>
      <stop offset=".45" stop-color="#10223d" stop-opacity=".24"/>
      <stop offset=".76" stop-color="#11646a" stop-opacity=".41"/>
      <stop offset=".84" stop-color="#0b2436" stop-opacity=".69"/>
      <stop offset=".93" stop-color="#13b6ae" stop-opacity=".34"/>
      <stop offset="1" stop-color="#0b4951" stop-opacity=".2"/>
    </radialGradient>
  </defs>
  <rect x="-512" y="-512" width="1024" height="1024" fill="url(#wash)"/>
  <g opacity=".79">
    <g fill="none" mask="url(#behindPans)">
      <path d="M0 -351L304 176H-304ZM0 351L-304 -176H304Z" stroke="${ink}" stroke-width="12" opacity=".42"/>
      <path d="M0 -351L304 176H-304ZM0 351L-304 -176H304Z" stroke="${jade}" stroke-width="5" opacity=".88"/>
      <circle r="305" stroke="${gold}" stroke-width="5" stroke-dasharray="127 32.7" stroke-dashoffset="63.5" opacity=".7"/>
    </g>
    <g fill="none" stroke="${ivory}" opacity=".68">
      <circle r="125" stroke-width="7"/>
      <circle r="144" stroke-dasharray="6 19.13" stroke-width="6"/>
    </g>
    <g transform="scale(.86)">
      <path d="M0 -238L21 -154L16 134L107 193H-107L-16 134L-21 -154Z" fill="${gold}" stroke="${ink}" stroke-width="9"/>
      <path d="M0 -205V157L-62 179H62L13 139L11 -139Z" fill="${ink}"/>
    </g>
  </g>
  <g fill="none">
    <circle r="383" stroke="${ink}" opacity=".72" stroke-width="69"/>
    <circle r="416" stroke="${ink}" stroke-width="18"/>
    <circle r="416" stroke="${gold}" stroke-width="10"/>
    <circle r="419" stroke="${ivory}" stroke-width="4"/>
    <circle r="401" stroke="${jade}" stroke-width="4"/>
    <circle r="356" stroke="${gold}" stroke-width="7"/>
    ${orbit(i => [-1, 1].map(side => `<path transform="rotate(${side * (i % 2 ? 11 : 7)}) translate(0 -379)"
      d="${marks[(i + (side < 0 ? 2 : 0)) % marks.length]}" stroke="${i % 2 ? ivory : jade}" stroke-width="6"/>`).join(''))}
  </g>
  ${orbit(i => i % 2 ? `
    <path d="M0 -495L29 -420L68 -390L29 -363L0 -311L-29 -363L-68 -390L-29 -420Z"
      fill="${ink}" stroke="${ink}" stroke-width="8"/>
    <path d="M0 -492L23 -415L63 -390L21 -374L0 -318L-21 -374L-63 -390L-23 -415Z" fill="${gold}"/>
    <path d="M0 -461L26 -391L0 -351L-26 -391Z" fill="${ink}"/>
    <path d="M0 -441L16 -391L0 -368L-16 -391Z" fill="${jade}"/>
    <path d="M0 -441L16 -391L0 -368Z" fill="#00aab1"/>
    <path d="M-66 -443L-31 -428L-13 -453L-30 -405Z M66 -443L31 -428L13 -453L30 -405Z" fill="${ivory}"/>
  ` : `
    <path d="M0 -430L25 -378L0 -326L-25 -378Z" fill="${ink}" stroke="${gold}" stroke-width="6"/>
    <path d="M0 -404L12 -378L0 -352L-12 -378Z" fill="${jade}"/>
  `)}
  </svg>
  <g transform="translate(256 960) scale(.96) translate(0 122)">
    <path d="M-258 -124Q-199 -87 0 -140Q199 -87 258 -124L220 -80L0 -105L-220 -80Z" fill="${gold}" stroke="${ink}" stroke-width="9"/>
    <path d="M0 -180L44 -122L0 -62L-44 -122Z" fill="${ink}" stroke="${gold}" stroke-width="8"/>
    <path d="M0 -154L22 -122L0 -90L-22 -122Z" fill="${jade}"/>
  </g>
  ${pan(608, '#b71d49', '#ff6968')}
  ${pan(800, '#1462bf', '#54deff')}
  <defs><radialGradient id="light">
    <stop stop-color="#ffffce"/>
    <stop offset=".42" stop-color="#ffcf59" stop-opacity=".67"/>
    <stop offset="1" stop-color="#ffb247" stop-opacity="0"/>
  </radialGradient></defs>
  <g transform="translate(72 1096)">
    <circle r="71" fill="url(#light)"/>
    <path d="M0 -64L8 -10L57 0L8 10L0 64L-8 10L-57 0L-8 -10Z" fill="#fffde1"/>
  </g>
</svg>`;

async function main() {
  const data = await sharp(Buffer.from(svg)).png({palette: true, colours: 256, dither: 0, compressionLevel: 9}).toBuffer();
  if (process.argv.includes('--check')) {
    if (!data.equals(fs.readFileSync(file))) throw Error('Rebuild ' + file);
  } else {
    fs.mkdirSync(path.dirname(file), {recursive: true});
    fs.writeFileSync(file, data);
  }
  console.log('judgment.png', data.length, 'bytes');
}
main();
