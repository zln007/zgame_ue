// Transparent HUD backplates, drawn directly at 2x for the same mip chain as the star icons.
const fs = require('node:fs');
const path = require('node:path');
const sharp = require('sharp');
const out = path.resolve(process.argv[2] || path.join(__dirname, '../../Content/B/card_hd/icons'));

// Rank color, lower glass, backlight, polished edge. Keep the order of Grade in ZLandscapeUI.
const ranks = [
  ['#86da61', '#1d4235', '#75b963', '#d3f8ac'],
  ['#4caaff', '#183666', '#479de2', '#baefff'],
  ['#bf68ff', '#482268', '#a365e0', '#eed2ff'],
  ['#ffb43d', '#6a341d', '#ed9236', '#fff0a0']
];
function windowArt(rank, [color, shade, light, edge]) {
  // Half of a tracery window. The open centre sits behind the sprite at x=64.
  const path = (d, fill, opacity=1) => `<path d="${d}" fill="${fill}" opacity="${opacity}"/>`;
  const mirror = content => content + `<g transform="translate(128 0) scale(-1 1)">${content}</g>`;
  const dark = '#160f29';
  const rays = [
    'M64 69L31 33L35 23Z','M64 69L40 17L47 11Z','M64 69L53 8L59 6Z'
  ].map(d => path(d, edge, .13)).join('');
  const arch = path('M23 68V44Q23 16 64 2Q105 16 105 44V68Z', 'url(#glass)');
  const trim = path('M23 66V44Q23 16 64 2Q26 18 26 44V66Z', color, .72) +
    path('M29 60V43Q29 21 61 8Q30.5 22 30.5 43V60Z', edge, .42) +
    path('M23 37L27 27L32 23L29 31Z', edge, .5);
  // The wing grows by one feather per tier. The gems remain visible beside wide poses.
  const wing = [
    ['M27 57Q17 56 10 45L27 49Z','M11 46L27 49V52Z'],
    ['M27 50Q13 47 6 31L27 39Z','M7 32L27 39V43Z'],
    ['M27 41Q12 33 5 13L29 29Z','M6 14L29 29L27 33Z']
  ].slice(0,rank-1).map(([body,rim]) =>
    path(body,dark)+path(body,color,.54)+path(rim,edge,.8)).join('');
  const gem = path('M25 35L32 48L25 61L18 48Z', dark) +
    path('M25 38L30 48L25 58L20 48Z', color) +
    path('M25 40L25 48H21Z', edge) + path('M21 48H29L25 56Z', shade, .82);
  const sill = path('M7 68L26 63H64V71H28Z', shade) +
    path('M7 68L26 63H64V64H27Z', color, .8) +
    path('M7 68H64V71H28Z', dark, .85) +
    path('M7 68L32 67H64V69H29Z', color) +
    path('M15 68L32 67L47 68Z', edge);
  return `<svg xmlns="http://www.w3.org/2000/svg" width="256" height="152" viewBox="0 0 128 76">
    <defs>
      <radialGradient id="glass" cx="50%" cy="72%" r="72%">
        <stop stop-color="${light}"/><stop offset=".36" stop-color="${light}" stop-opacity=".85"/>
        <stop offset=".82" stop-color="${shade}"/><stop offset="1" stop-color="${shade}" stop-opacity=".6"/>
      </radialGradient>
      <linearGradient id="foot"><stop stop-color="${shade}" stop-opacity="0"/>
        <stop offset=".5" stop-color="${color}" stop-opacity=".55"/>
        <stop offset="1" stop-color="${shade}" stop-opacity="0"/></linearGradient>
    </defs>
    ${arch}${mirror(rays + trim + wing + gem)}
    <ellipse cx="64" cy="64" rx="61" ry="9" fill="url(#foot)"/>
    ${mirror(sill)}
    <ellipse cx="64" cy="68" rx="26" ry="3.5" fill="${dark}" opacity=".7"/>
  </svg>`;
}
async function build() {
  fs.mkdirSync(out, {recursive: true});
  for (const [i, colors] of ranks.entries()) {
    await sharp(Buffer.from(windowArt(i+1, colors))).png({compressionLevel: 9})
      .toFile(path.join(out, 'troop_rank_' + (i+1) + '.png'));
  }
}
build().catch(e => { console.error(e); process.exitCode = 1; });
