// The vista doubles as the lobby preview. In battle only its skyline strip is sampled.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const project = path.resolve(__dirname, '..');
const art = path.resolve(project, '../../../SrcTexture/demo/沉沙古关/v1');
const destination = path.join(project, 'Content/B/textures/sunken_pass');
fs.mkdirSync(destination, {recursive: true});
for (const [name, source, width, height, alpha] of [
  ['vista', 'desert', 1672, 941, false],
  ['sand', 'sand', 1254, 1254, false],
  ['ruins', 'ruins', 2172, 724, true],
  ['relics', 'relics', 2172, 724, true],
]) {
  const png = fs.readFileSync(path.join(art, source + '.png'));
  assert.equal(png.readUInt32BE(0), 0x89504e47);
  assert.deepEqual([png.readUInt32BE(16), png.readUInt32BE(20)], [width, height], name);
  if (alpha) assert.equal(png[25], 6, name + ' must be RGBA');
  const file = path.join(destination, name + '.png');
  if (!fs.existsSync(file) || !fs.readFileSync(file).equals(png)) fs.writeFileSync(file, png);
  console.log(name, width, height, png.length);
}
