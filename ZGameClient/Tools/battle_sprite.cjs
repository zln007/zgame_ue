// The approved 60% baseline is measured from the original take, not from
// frames137. Apply the 10% increase exactly once even on repeated exports.
const battleRatio = 0.66;

// UE's masked material interpolates straight RGB before testing opacity.
// Recover the ink colour on bright matte fringes, without shrinking the
// silhouette or touching fully covered bone, steel or transparent effects.
function cleanMatte(rgba, side) {
  const src = Buffer.from(rgba);
  const pitch = side * 4;
  const luma = p => (src[p] * 54 + src[p + 1] * 183 + src[p + 2] * 19) / 256;
  for (let p = 0; p < src.length; p += 4) {
    const alpha = src[p + 3];
    if (alpha === 0) {
      // Ringing from a resample can leave white RGB even at zero coverage.
      rgba[p] = rgba[p+1] = rgba[p+2] = 0;
      continue;
    }
    if (alpha >= 220 || Math.min(src[p],src[p+1],src[p+2]) < 58) continue;
    const value = luma(p);
    const px = (p / 4) % side, py = Math.floor(p / pitch);
    let outside = false, best = Infinity, ink = -1;
    for (let y = -3; y <= 3; ++y) for (let x = -3; x <= 3; ++x) {
      if (px+x<0 || py+y<0 || px+x>=side || py+y>=side) continue;
      const q = p + y*pitch + x*4, a = src[q+3], d = x*x + y*y;
      if (d <= 2 && a <= 48) outside = true;
      if (d === 0 || d > 10 || a < 180 || a <= alpha) continue;
      const dark = luma(q);
      if (dark > 110 || dark > value - 35) continue;
      const score = dark + 12*d;
      if (score < best) {best = score; ink = q;}
    }
    if (!outside || ink < 0) continue;
    // A pale, isolated texel beside the outline can pass UE's opacity test
    // by itself. Keep streaks and glints connected to any substantial mark.
    if (alpha < 160 && value > 155 && Math.min(src[p],src[p+1],src[p+2]) >= 135) {
      let neighbours = 0;
      for (let y=-1; y<=1; ++y) for (let x=-1; x<=1; ++x)
        if ((x||y) && src[p+y*pitch+x*4+3]>=64) neighbours++;
      if (!neighbours) {
        rgba.fill(0,p,p+4);
        continue;
      }
    }
    const amount = Math.min(1, (220 - alpha)/52);
    for (let c = 0; c < 3; ++c)
      rgba[p+c] = Math.round(src[p+c] + (src[ink+c] - src[p+c])*amount);
  }
}
// Git may check out a manifest as CRLF on Windows. Always compare PNGs byte for byte.
function sameExport(file, bytes) {
  const fs = require('node:fs');
  if (!fs.existsSync(file)) return false;
  const old = fs.readFileSync(file);
  return old.equals(bytes) || (file.endsWith('.json') && old.toString().replaceAll('\r\n','\n') === bytes.toString());
}
module.exports = {battleRatio,cleanMatte,sameExport};
