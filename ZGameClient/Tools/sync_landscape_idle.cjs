// Sync idle clips, offsets[0], and idleLayout for all active appearances in
// Content/B/config/Landscape.json from ArtSource/battleunits without touching
// any other config fields or requiring fontTools.
const fs = require('node:fs');
const path = require('node:path');
const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');

const project = path.resolve(__dirname, '..');
const artRoot = path.join(project, 'ArtSource/battleunits');
const landscapePath = path.join(project, 'Content/B/config/Landscape.json');
const python = process.env.ZGAME_PYTHON || (process.platform === 'win32' ? 'python' : 'python3');

const data = JSON.parse(fs.readFileSync(landscapePath, 'utf8'));
const forms = [...data.units, ...(data.neutralUnits || [])].flatMap(u => u.advPortrait ? [u, u.advPortrait] : [u]);

for (const form of forms) {
  const animPath = path.join(artRoot, form.dir, 'animation.json');
  const anim = JSON.parse(fs.readFileSync(animPath, 'utf8'));
  const idle = anim.actions.idle;
  assert(idle && idle.durationMs?.length > 0, 'Missing idle clip: ' + form.dir);
  for (let i = 1; i <= idle.durationMs.length; i++) {
    fs.accessSync(path.join(artRoot, form.dir, 'idle', i + '.png'));
  }
  form.clips.idle = idle.durationMs;
  if (Array.isArray(form.offsets) && form.offsets.length > 0 && idle.spriteOffset) {
    form.offsets[0] = idle.spriteOffset;
  }
}

const idleLayouts = JSON.parse(execFileSync(python, [path.join(__dirname, 'idle_layout.py')], {
  input: JSON.stringify(forms.map(u => [u.dir, u.clips.idle.length])),
  encoding: 'utf8'
}));
assert.equal(idleLayouts.length, forms.length);
forms.forEach((u, i) => { u.idleLayout = idleLayouts[i]; });

fs.writeFileSync(landscapePath, JSON.stringify(data, null, 2) + '\n');
console.log(`Synced Landscape.json idle metadata for ${forms.length} active forms.`);
