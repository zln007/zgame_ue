// Editable vector skins for the landscape result screen. Rasterize at 2x directly,
// with no resizing of UI sprites. Only the three fixed headings use outlined type.
const fs = require('node:fs');
const path = require('node:path');
const { execFileSync } = require('node:child_process');
const sharp = require(require.resolve('sharp', { paths: [path.join(__dirname, 'card_art')] }));
const dest = path.resolve(__dirname, '../Content/B/common/results');
const font = path.resolve(__dirname, '../../../../tools/fonts/src/NotoSansSC[wght].ttf');
const glyphs = JSON.parse(execFileSync('python3', ['-c', `
import json, sys
from fontTools.ttLib import TTFont
from fontTools.pens.svgPathPen import SVGPathPen
font = TTFont(sys.argv[1])
chars = font.getBestCmap()
face = font.getGlyphSet(location={'wght': 900})
paths = {}
for c in '胜利战败平局':
    pen = SVGPathPen(face, ntos=lambda n: str(round(n, 1)))
    face[chars[ord(c)]].draw(pen)
    paths[c] = pen.getCommands()
print(json.dumps(paths))
`, font]));

const mirror = svg => svg + '<g transform="scale(-1 1)">' + svg + '</g>';
const gradient = (id, ...colors) => `<linearGradient id="${id}" x2="0" y2="100%">` +
  colors.map((c,i) => `<stop offset="${i/(colors.length-1)}" stop-color="${c.startsWith("#") ? c : "#"+c}"/>`).join('') + '</linearGradient>';
const ink = '#170f22';
const gold = gradient('gold', 'fff6a4','ffcd54','cf7a27','ffdf77','a6531c');
const steel = gradient('steel','e4f6ff','90b9dc','475070','8389ad','343857');
const spark = (x,y,s) => `<path transform="translate(${x} ${y}) scale(${s})" stroke="none" fill="#fff6ba"
 d="M0 -22 Q2 -3 17 0 Q2 3 0 22 Q-3 3 -17 0 Q-3 -2 0 -22Z"/>`;

function crown() {
  return `<path fill="#ad4f17" d="M-82 47L-34 80L0 22L34 80L82 47L62 127H-62Z"/>
    <path fill="url(#gold)" d="M-84 46L-41 73L0 16L41 73L84 46L66 121L0 104L-66 121Z"/>
    ${mirror(`<path fill="#fff7af" stroke="none" d="M0 24L-37 81L-30 85L0 43L36 80Z"/>
      <path stroke="none" fill="#c46017" d="M-76 58L-42 80L-59 96Z"/>
      <circle cx="-84" cy="45" r="10" fill="#ffc53c" stroke-width="5"/>
      <circle cx="-87" cy="42" r="4" fill="#fff7bf" stroke="none"/>`)}
    <path d="M0 43L23 71L0 99L-23 71Z" fill="#27bfff" stroke="#743217" stroke-width="6"/>
    <path d="M0 48L18 71H0L-18 71Z" fill="#a8fcff" stroke="none"/>
    <path d="M18 71H0V94Z" fill="#235bd7" stroke="none"/>
    ${spark(-12,64,.72)}`;
}
function helmet() {
  return `<path fill="url(#steel)" d="M-73 122V79Q-72 37 -25 29L0 14L25 29Q72 37 73 79V122Z"/>
    ${mirror(`<path fill="#40425f" stroke-width="5" d="M-49 95L-70 114L-84 75L-68 80L-107 35L-96 83L-87 110Z"/>
      <path fill="#cdd3e7" stroke="none" d="M-63 67Q-55 45 -26 37L-29 46Z"/>
      <path fill="#1e1829" d="M-69 67L-6 81V106H-68Z"/>
      <path fill="#ff524b" stroke="none" d="M-58 77L-15 85L-18 96L-45 89Z"/>`)}
    <path fill="#737e9f" stroke-width="5" d="M0 14L14 27L9 86L0 104L-9 86L-14 27Z"/>
    <path fill="#afbcd3" stroke="none" d="M0 19L-11 28L-6 85L0 97Z"/>
    <path fill="none" stroke-width="4" d="M42 33L27 53L42 52L37 65"/>`;
}
function blades() {
  return `${mirror(`<path fill="#86a8cc" d="M-55 134L64 27L108 18L95 60L-6 140Z"/>
      <path stroke="none" fill="#ebfdff" d="M-40 126L67 31L99 24L-20 132Z"/>`)}
    <path fill="url(#gold)" d="M0 37L54 56L48 92L0 123L-48 92L-54 56Z"/>
    <path fill="#317bbe" stroke-width="4" d="M0 50L40 64L36 88L0 117L-36 88L-40 64Z"/>
    <path stroke="none" fill="#a6f6ff" d="M-20 69H20V76H-20ZM-20 82H20V89H-20Z"/>`;
}

function heading(title, emblem, palette) {
  const [metal, light, body, fold, dark, top, bottom] = palette;
  const side = `
    <path fill="${fold}" d="M-184 167L-299 168L-397 138L-360 208L-395 259Q-320 288 -208 285L-164 246Z"/>
    <path stroke="${light}" stroke-width="4" fill="none" d="M-266 188L-371 160L-344 210L-373 252Q-289 274 -220 270"/>
    <path fill="${dark}" d="M-209 285L-250 235L-178 203Z"/>
    <path fill="url(#${metal})" d="M-148 169Q-264 180 -310 114L-282 116Q-328 95 -343 65L-307 71Q-348 46 -355 16Q-308 43 -224 46Q-167 48 -133 115Z"/>
    <path stroke="none" fill="${light}" d="M-343 26Q-312 45 -226 50Q-181 52 -153 99L-204 75Q-286 70 -316 52Z"/>
    <path stroke="${dark}" stroke-width="5" fill="none" d="M-321 65L-234 86Q-193 93 -183 111M-297 111L-226 118"/>
    <path stroke="none" fill="${light}" d="M-327 75L-258 88L-220 108L-297 97Z"/>
    <path stroke="none" fill="${light}" d="M-298 121L-248 127L-213 148L-270 143Z"/>`;
  const type = [...title].map((c,i) => `<path transform="translate(${i ? 2 : -128} 220) skewX(-7) scale(.126 -.123)" d="${glyphs[c]}"/>`).join('');
  return `<defs>${gold}${steel}${gradient('cloth',body,body,fold)}
    ${gradient('type', bottom,top,top,'fffdec')}
    <g id="typeface">${type}</g></defs>
    ${mirror(side)}
    ${emblem()}
    <path fill="url(#${metal})" d="M-276 130Q0 47 276 130L260 254Q0 206 -260 254Z"/>
    <path stroke="${dark}" stroke-width="4" fill="url(#cloth)" d="M-263 139Q0 63 263 139L250 240Q0 193 -250 240Z"/>
    ${mirror(`<path fill="${fold}" stroke="none" d="M-259 141L-247 237L-157 220L-219 201L-183 188L-235 163L-189 139Z"/>
      <path fill="url(#${metal})" stroke="${dark}" stroke-width="5" d="M-198 145L-184 172L-164 180L-184 190L-198 216L-211 191L-232 180L-211 172Z"/>
      <path fill="${light}" stroke="none" d="M-198 152V180H-222L-208 174Z"/>`)}
    <g transform="translate(2 7)" stroke="${ink}" stroke-width="148" fill="${ink}"><use xlink:href="#typeface"/></g>
    <g stroke="${ink}" stroke-width="128" fill="${ink}"><use xlink:href="#typeface"/></g>
    <g transform="translate(1 6)" fill="${dark}" stroke="${dark}" stroke-width="30"><use xlink:href="#typeface"/></g>
    <g fill="url(#type)" stroke="none"><use xlink:href="#typeface"/></g>
    ${emblem === crown ? spark(-266,126,1.25) + spark(315,55,.9) + spark(113,113,.7) : ''}`;
}

// The plate and cloth are separate so a red-side player can see their own team on the left.
function board() {
  const corner = `<path fill="url(#gold)" d="M-542 82V35L-513 6H-455L-474 25H-496L-520 49V66Z"/>
    <path fill="#673f3a" stroke-width="3" d="M-537 39L-510 12H-493L-537 55Z"/>
    <path fill="#f9ca63" stroke-width="4" d="M-513 16L-497 33L-513 50L-529 33Z"/>
    <path fill="#fff5a6" stroke="none" d="M-513 20V34H-525Z"/>`;
  return `<defs>${gold}${gradient('frame','847096','534567','342741')}
    ${gradient('night','352640','201b35','17132a')}</defs>
    <path d="M-541 45L-507 11H507L541 45V516L507 550H-507L-541 516Z" fill="#100e21" stroke-width="13"/>
    <path d="M-539 42L-509 12H509L539 42V506L509 536H-509L-539 506Z" stroke="url(#gold)" stroke-width="5" fill="url(#frame)"/>
    <path d="M-523 50L-499 26H499L523 50V498L499 522H-499L-523 498Z" fill="url(#night)" stroke-width="6"/>
    <path d="M-516 51L-497 32H497L516 51V497L497 516H-497L-516 497Z" fill="none" stroke="#a67a50" stroke-width="2"/>
    ${mirror(corner)}
    <g transform="translate(0 548) scale(1 -1)">${mirror(corner)}</g>
    ${mirror(`<path stroke="#765741" stroke-width="2" d="M-477 132H-16M-477 442H-16"/>
      <path fill="#ffcf69" stroke="#4c302d" stroke-width="2" d="M-248 84L-190 81L-184 84L-190 87Z"/>
      <path fill="url(#gold)" stroke-width="3" d="M-181 84L-172 75L-163 84L-172 93Z"/>
      <circle cx="-531" cy="274" r="6" fill="url(#gold)" stroke-width="2"/>`)}
    ${[132,442].map(y => `<path transform="translate(0 ${y})" fill="#c2965c" stroke="none" d="M-14 0L0 -6L14 0L0 6Z"/>`).join('')}
    <path fill="url(#gold)" stroke-width="5" d="M-53 528L-20 526L0 514L20 526L53 528L0 556Z"/>
    <path fill="#9156d5" stroke-width="4" d="M-14 534L0 523L14 534L0 546Z"/>
    <path fill="#dfcaff" stroke="none" d="M-10 534L0 526L9 534Z"/>`;
}

function standard(hi, mid, base) {
  return `<defs>${gold}${gradient('banner',hi,mid,base)}</defs>
    <path fill="url(#banner)" d="M-94 19H94V283L0 319L-94 283Z"/>
    <path fill="none" stroke="${hi}" stroke-width="3" d="M-84 22V276L0 308L84 276V22"/>
    ${mirror(`<path stroke="none" fill="${base}" opacity=".46" d="M-79 28H-43L-60 105L-68 57L-79 203Z"/>
      <path stroke="none" fill="#fff" opacity=".07" d="M-36 32H-16L-42 213L-64 208Z"/>
      <path fill="none" stroke="${hi}" stroke-width="2" d="M-68 266L-19 285"/>`)}
    <path fill="url(#gold)" stroke-width="4" d="M-109 17L-98 6L-89 12H89L98 6L109 17L98 28L89 23H-89L-98 28Z"/>
    <path fill="url(#gold)" stroke-width="3" d="M0 277L10 287L0 297L-10 287Z"/>`;
}

function button(primary) {
  const [rim, light, face, shade] = primary
    ? ['#ffde81','#fff5a1','#ffca39','#c26a1b'] : ['#908ab5','#aba6d6','#554f80','#30294c'];
  return `<defs>${gradient('button',face,shade)}</defs>
    <path d="M-158 24L-139 5H139L158 24V76L139 95H-139L-158 76Z" fill="${shade}"/>
    <path d="M-154 24L-138 8H138L154 24V66L138 82H-138L-154 66Z" stroke="${rim}" stroke-width="5" fill="url(#button)"/>
    <path d="M-149 31V24L-136 12H136L148 24V31L133 19H-133Z" stroke="none" fill="${light}"/>
    ${mirror(`<path d="M-137 46L-127 34L-117 46L-127 58Z" fill="${light}" stroke="${shade}" stroke-width="4"/>`)}`;
}

async function write(name, width, height, body) {
  const svg = `<svg xmlns="http://www.w3.org/2000/svg" xmlns:xlink="http://www.w3.org/1999/xlink"
      width="${2*width}" height="${2*height}" viewBox="${-width/2} 0 ${width} ${height}"
      stroke="${ink}" stroke-width="8" stroke-linejoin="round" stroke-linecap="round">${body}</svg>`;
  const png = await sharp(Buffer.from(svg)).png({compressionLevel:9}).toBuffer();
  const file = path.join(dest, name + '.png');
  if (fs.existsSync(file) && png.equals(fs.readFileSync(file))) return;
  if (process.argv.includes('--check')) throw Error('Out of date: ' + file);
  fs.writeFileSync(file, png);
}

async function main() {
  if (!process.argv.includes('--check')) fs.mkdirSync(dest, {recursive:true});
  await write('victory', 820, 300, heading('胜利', crown,
    ['gold','#fff6af','#df372a','#a61928','#712019','#ffec77','#ffb328']));
  await write('defeat', 820, 300, heading('战败', helmet,
    ['steel','#cbd2ef','#57345e','#372338','#401528','#ffa793','#ef5e5d']));
  await write('draw', 820, 300, heading('平局', blades,
    ['steel','#d6eeff','#3373ac','#254275','#203254','#cef7ff','#6db8f8']));
  await write('board', 1100, 560, board());
  await write('blue', 224, 328, standard('#57caff','#1e65b2','#142b64'));
  await write('red', 224, 328, standard('#ff8181','#af244d','#61182f'));
  await write('primary', 328, 100, button(true));
  await write('secondary', 328, 100, button(false));
}
main().catch(e => { console.error(e); process.exitCode = 1; });
