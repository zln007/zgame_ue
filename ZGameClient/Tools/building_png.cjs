// Lossless encoding of the finished RGBA8 canvas. Never resample the artwork here.
const assert = require('node:assert/strict');
const {execFileSync} = require('node:child_process');
const zlib = require('node:zlib');
const sharp = require(require.resolve('sharp', {paths:[__dirname, require('node:path').join(__dirname, 'card_art')]}));

// Keep all non-image chunks (including colour and density) in their original order.
function framing(png) {
  let start, end;
  for (let i = 8; i < png.length;) {
    const next = i + 12 + png.readUInt32BE(i);
    assert(next <= png.length, 'Truncated PNG chunk');
    if (png.toString('ascii', i + 4, i + 8) === 'IDAT') {
      assert(end === undefined || end === i, 'Non-consecutive IDAT chunks');
      start ??= i;
      end = next;
    }
    i = next;
  }
  assert(start !== undefined, 'Missing IDAT');
  return [png.subarray(0, start), png.subarray(end)];
}

// Try two estimates of row cost: entropy favouring zero runs, and residual bit length.
// Each row has the PNG filter byte followed by four channels per pixel.
function filteredRows(pixels, stride, entropy) {
  const rows = [];
  for (let offset = 0; offset < pixels.length; offset += stride) {
    const options = [0, 1, 2, 3, 4].map(type => Buffer.alloc(stride + 1, type));
    for (let x = 0; x < stride; ++x) {
      const i = offset + x;
      const a = x >= 4 ? pixels[i - 4] : 0;
      const b = offset ? pixels[i - stride] : 0;
      const c = offset && x >= 4 ? pixels[i - stride - 4] : 0;
      const pa = Math.abs(b - c), pb = Math.abs(a - c), pc = Math.abs(a + b - 2 * c);
      const paeth = pa <= pb && pa <= pc ? a : pb <= pc ? b : c;
      const predictors = [0, a, b, (a + b) >> 1, paeth];
      for (let k = 0; k < options.length; ++k) options[k][x + 1] = (pixels[i] - predictors[k]) & 255;
    }
    let best, cost = Infinity;
    for (const row of options) {
      let score = 0;
      if (entropy) {
        const counts = new Uint32Array(256);
        for (const v of row) ++counts[v];
        for (const n of counts) if (n) score -= n * Math.log2(n);
        score -= counts[0] * .26;
      } else {
        for (let i = 1; i < row.length; i++) score += Math.log2(1 + Math.min(row[i], 256 - row[i]));
      }
      if (score < cost) { best = row; cost = score; }
    }
    rows.push(best);
  }
  return Buffer.concat(rows);
}

function packRows(python, rows, [prefix, suffix]) {
  // The optional compressor receives only a byte stream, never a file or a path.
  const stream = execFileSync(python, ['-c',
    'import sys,zopfli.zlib; sys.stdout.buffer.write(zopfli.zlib.compress(sys.stdin.buffer.read(),numiterations=24))'
  ], {input: rows, timeout: 120000, maxBuffer: rows.length * 2 + 1024});
  assert(zlib.inflateSync(stream).equals(rows), 'Deflate round trip failed');
  const chunk = Buffer.alloc(stream.length + 12);
  chunk.writeUInt32BE(stream.length);
  chunk.write('IDAT', 4);
  stream.copy(chunk, 8);
  chunk.writeUInt32BE(zlib.crc32(chunk.subarray(4, -4)), chunk.length - 4);
  return Buffer.concat([prefix, chunk, suffix]);
}

async function smallestBuildingPNG(original, existing, python = process.env.Z_ABBEY_ZOPFLI_PYTHON) {
  const {data, info} = await sharp(original).raw().toBuffer({resolveWithObject: true});
  const frame = framing(original);
  assert(info.channels === 4 && original[24] === 8 && original[25] === 6 && original[28] === 0,
    'Expected non-interlaced RGBA8 building');
  async function sameImage(candidate) {
    if (!framing(candidate).every((buf, i) => buf.equals(frame[i]))) return false;
    const pixels = await sharp(candidate, {failOn: 'warning'}).raw().toBuffer();
    return data.equals(pixels);
  }
  let best = original;
  async function consider(candidate) {
    assert(await sameImage(candidate), 'PNG encoding changed pixels or metadata');
    if (candidate.length < best.length) best = candidate;
  }
  await consider(await sharp(original).png({compressionLevel: 9, adaptiveFiltering: true}).toBuffer());
  if (python) {
    for (const entropy of [true, false]) {
      await consider(packRows(python, filteredRows(data, info.width * 4, entropy), frame));
    }
  }
  // A re-export without Zopfli must not expand a previously optimised file.
  if (existing && existing.length <= best.length && await sameImage(existing)) return existing;
  return best;
}

module.exports = {smallestBuildingPNG};
