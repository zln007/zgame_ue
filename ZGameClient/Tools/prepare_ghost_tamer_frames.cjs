// Register base 御鬼者 (ghost_tamer) and advanced 半神御鬼者 (ghost_tamer_v2) from transparent GIF masters.
// Keep boot line and character scale consistent across idle, run and attack.
const prepare = require('./registered_gif.cjs');

const baseTakes = {
  idle: {
    size: [382, 414], pages: 36, delayMs: 60, anchor: [211, 407], ppu: 8.8, loop: true,
    ids: [0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34],
    times: Array(18).fill(120)
  },
  run: {
    size: [460, 496], pages: 36, delayMs: 60, anchor: [248, 488], ppu: 10.28, loop: true,
    // Space the poses by boot travel. Keep the passing step at 31 before
    // the long reach at 33, then land on 16 without holding the reach twice.
    ids: [16, 18, 20, 22, 26, 29, 31, 33],
    times: Array(8).fill(110)
  },
  // Source frame 6 (zero-based) is the first full forward thrust of the runic ritual dagger.
  attack: {
    size: [624, 404], pages: 36, delayMs: 50, anchor: [332, 402], ppu: 8.8, hit: 5,
    ids: [0, 3, 4, 5, 6, 7, 9, 12, 15, 16, 17, 18, 20, 22],
    times: [45, 45, 45, 45, 55, 55, 50, 50, 45, 45, 45, 45, 45, 45]
  }
};

const advTakes = {
  idle: {
    size: [378, 406], pages: 36, delayMs: 50, anchor: [215, 403], ppu: 8.15, loop: true,
    ids: [0, 2, 4, 6, 8, 10, 12, 14, 16, 18, 20, 22, 24, 26, 28, 30, 32, 34],
    times: Array(18).fill(100)
  },
  run: {
    size: [382, 428], pages: 36, delayMs: 60, anchor: [201, 418], ppu: 8.15, loop: true,
    ids: [0, 2, 4, 6, 8, 10, 12, 14],
    times: Array(8).fill(110)
  },
  // Source frame 14 (zero-based) is the first full forward thrust of the runic greatsword.
  attack: {
    size: [610, 400], pages: 36, delayMs: 40, anchor: [329, 390], ppu: 7.88, hit: 5,
    ids: [0, 11, 12, 13, 14, 15, 17, 19, 21, 22, 23, 24, 26, 27],
    times: [45, 45, 45, 45, 55, 55, 50, 50, 45, 45, 45, 45, 45, 45]
  }
};

async function main() {
  const only = process.argv.slice(2).filter(a => !a.startsWith('--'));
  const jobs = [
    { unit: 'ghost_tamer', name: '御鬼者', takes: baseTakes },
    { unit: 'ghost_tamer_v2', name: '半神御鬼者', takes: advTakes }
  ].filter(j => !only.length || only.includes(j.unit));
  for (const job of jobs) {
    await prepare({ ...job, logicalFallback: true });
  }
}

main().catch(e => { console.error(e); process.exitCode = 1; });
