// Basic attacks only. The royal take already has its impact painted, while
// the heavy take has clean impact and recovery poses from export_battle_hd.
const assert = require('node:assert/strict');
const sharp = require(require.resolve('sharp', { paths: [__dirname, __dirname + '/card_art'] }));

// On the two royal windup cels the premature trail is a separate island
// touching the right edge. Follow that island, not a colour key on the rider.
function removeWindupTrail(data, w, h) {
  const pending = [];
  function visit(x, y) {
    if (x < 0 || x >= w || y < 0 || y >= h) return;
    const p = 4 * (y * w + x);
    if (!data[p + 3]) return;
    assert(data[p + 3] < 255 && data[p + 2] > data[p], 'Royal trail touches the pose');
    data.fill(0, p, p + 4);
    pending.push([x, y]);
  }
  for (let y = 0; y < h; y++) visit(w - 1, y);
  assert(pending.length, 'Missing royal windup trail');
  while (pending.length) {
    const [x, y] = pending.pop();
    for (let j = y - 1; j <= y + 1; j++)
      for (let i = x - 1; i <= x + 1; i++) visit(i, j);
  }
}

// Match the royal sweep in registered space, before the 7 px hoof offset.
// The inner edge meets all three tip positions (245,136), (240,174),
// (237,176). Hold the arc still while the blade travels down it.
function sweep(side) {
  return `<svg xmlns="http://www.w3.org/2000/svg" width="${side}" height="${side}" viewBox="0 0 343 343">
    <path fill="#468ed0" fill-opacity=".68" d="M163 81 C267 95 310 150 228 214 C253 147 218 105 163 81Z"/>
    <path fill="#84ddff" fill-opacity=".91" d="M165 82 C264 97 304 151 228 214 C258 147 222 106 165 82Z"/>
    <path fill="#c7f6ff" d="M165 82 C260 99 296 150 228 214 C272 148 231 105 165 82Z"/>
    <path fill="#fffef6" d="M165 82 C257 99 293 150 228 214 C277 149 234 102 165 82Z"/>
    <path fill="#b1efff" fill-opacity=".8" d="M185 96 Q221 114 229 146 Q215 114 185 96Z"/>
    <path fill="#e9fdff" fill-opacity=".87" d="M260 123 Q292 162 244 205 Q286 163 260 123Z"/>
  </svg>`;
}

async function heavyImpact(rgba, side, age) {
  const opacity = [1, .68, .21][age];
  if (!opacity) return;
  const fx = await sharp(Buffer.from(sweep(side))).raw().toBuffer();
  // Straight RGBA, effect behind the body. Preserve every opaque body texel.
  for (let p = 0; p < fx.length; p += 4) {
    const a = rgba[p + 3], back = fx[p + 3] * opacity * (1 - a / 255);
    if (!back || a + back < .5) continue;
    for (let c = p; c < p + 3; c++)
      rgba[c] = Math.round((rgba[c] * a + fx[c] * back) / (a + back));
    rgba[p + 3] = Math.round(a + back);
  }
}

module.exports = { removeWindupTrail, heavyImpact };
