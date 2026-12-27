#!/usr/bin/env node
/**
 * TestAudio 试听与规范入库工具（零依赖 Node.js）
 *
 * 功能：
 * 1. 扫描 Content/TestAudio/ 下的 .uasset（内嵌 RIFF/WAVE）与直存 .wav/.mp3/.ogg，支持浏览器试听、波形定位、搜索、筛选、收藏、快捷键。
 * 2. 校验 Content/TestAudio 打包隔离规则（DefaultGame.ini DirectoriesToNeverCook + 零引用检查）。
 * 3. 将选中的音效转换（可选单声道/重采样为规范 PCM16 WAV），归档至 ArtSource/，
 *    并通过独立后台 UnrealEditor-Cmd.exe 进程导入到 Content/B/ 对应的规范目录，同时按需更新 DefaultGame.ini 与 manifest.json。
 *
 * 用法：
 *   node Tools/test_audio_browser.cjs                 # 启动本地试听 Web 工具
 *   node Tools/test_audio_browser.cjs --no-open       # 启动但不自动打开浏览器
 *   node Tools/test_audio_browser.cjs --port 48721    # 指定端口
 *   node Tools/test_audio_browser.cjs --check         # 检查打包隔离规则与 TestAudio 资源索引
 *   node Tools/test_audio_browser.cjs --adopt <rel> --category <battle_sfx|building_sfx|ui_sfx|battleunit|music> [--unit <dir>] --name <name> [--mono|--keep-channels] [--rate <hz>] [--loop] [--force-inline] [--bink] [--overwrite]
 */
'use strict';

const fs = require('fs');
const path = require('path');
const http = require('http');
const vm = require('vm');
const { spawn, spawnSync } = require('child_process');

const PROJECT_DIR = path.resolve(__dirname, '..');
const UPROJECT_PATH = path.join(PROJECT_DIR, 'ZGameClient.uproject');
const IMPORT_SCRIPT = path.join(__dirname, 'import_test_audio_asset.py');
const HTML_PATH = path.join(__dirname, 'test_audio_browser.html');
const TEST_AUDIO_DIR = path.join(PROJECT_DIR, 'Content', 'TestAudio');
const CONTENT_B_DIR = path.join(PROJECT_DIR, 'Content', 'B');
const BATTLEUNITS_DIR = path.join(CONTENT_B_DIR, 'battleunits');
const DEFAULT_GAME_INI = path.join(PROJECT_DIR, 'Config', 'DefaultGame.ini');
const ART_SOURCE_BATTLE_SFX = path.join(PROJECT_DIR, 'ArtSource', 'battle_sfx');
const ADOPTED_DIR = path.join(PROJECT_DIR, 'ArtSource', 'adopted_audio');
const MANIFEST_PATH = path.join(ADOPTED_DIR, 'manifest.json');
const SAVED_TOOL_DIR = path.join(PROJECT_DIR, 'Saved', 'TestAudioBrowser');
const FAVORITES_PATH = path.join(SAVED_TOOL_DIR, 'favorites.json');
const JOBS_DIR = path.join(SAVED_TOOL_DIR, 'jobs');
const LOGS_DIR = path.join(PROJECT_DIR, 'Saved', 'Logs');

const DIRECT_AUDIO_EXTS = new Set(['.wav', '.mp3', '.ogg']);
const MIME_BY_EXT = {
  '.wav': 'audio/wav',
  '.mp3': 'audio/mpeg',
  '.ogg': 'audio/ogg',
};

const NEVER_COOK_LINE = '+DirectoriesToNeverCook=(Path="/Game/TestAudio")';

function resolveUeCmd() {
  const candidates = [];
  if (process.env.UE_EDITOR_CMD) candidates.push(process.env.UE_EDITOR_CMD);
  if (process.env.UE_ENGINE_DIR) {
    candidates.push(path.join(process.env.UE_ENGINE_DIR, 'Binaries', 'Win64', 'UnrealEditor-Cmd.exe'));
    candidates.push(path.join(process.env.UE_ENGINE_DIR, 'Binaries', 'Mac', 'UnrealEditor-Cmd'));
  }
  candidates.push('C:/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe');
  candidates.push('C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealEditor-Cmd.exe');
  for (const c of candidates) {
    if (c && fs.existsSync(c)) return path.resolve(c);
  }
  return null;
}

function toPosix(p) {
  return p.split(path.sep).join('/');
}

function ensureDir(dir) {
  fs.mkdirSync(dir, { recursive: true });
}

function readJsonSafe(filePath, fallback) {
  try {
    if (!fs.existsSync(filePath)) return fallback;
    return JSON.parse(fs.readFileSync(filePath, 'utf8'));
  } catch {
    return fallback;
  }
}

function writeJson(filePath, data) {
  ensureDir(path.dirname(filePath));
  fs.writeFileSync(filePath, JSON.stringify(data, null, 2) + '\n', 'utf8');
}

function isSubPath(parentDir, targetPath) {
  const rel = path.relative(path.resolve(parentDir), path.resolve(targetPath));
  return rel === '' || (!rel.startsWith('..') && !path.isAbsolute(rel));
}

function resolveTestAudioPath(rel) {
  if (!rel || typeof rel !== 'string') throw new Error('无效的相对路径');
  const normalized = rel.replace(/\\/g, '/').replace(/^\/+/, '');
  const full = path.resolve(TEST_AUDIO_DIR, normalized);
  if (!isSubPath(TEST_AUDIO_DIR, full)) {
    throw new Error('路径越界：只允许访问 Content/TestAudio 内的文件');
  }
  if (!fs.existsSync(full) || !fs.statSync(full).isFile()) {
    throw new Error(`找不到音频文件: ${rel}`);
  }
  return { full, rel: normalized };
}

/**
 * 在 Buffer 中查找内嵌的标准 RIFF....WAVE 结构并解析 fmt / data 块。
 * 若头部分块信息超出 Buffer 长度，返回 { needFull: true } 以便调用方完整读取。
 */
function parseEmbeddedWave(buf, allowPartial) {
  let pos = 0;
  while (pos <= buf.length - 12) {
    const riff = buf.indexOf('RIFF', pos, 'ascii');
    if (riff < 0 || riff + 12 > buf.length) break;
    if (buf.toString('ascii', riff + 8, riff + 12) === 'WAVE') {
      const riffSize = buf.readUInt32LE(riff + 4);
      const totalSize = riffSize + 8;
      if (riffSize >= 36) {
        if (!allowPartial && riff + totalSize > buf.length) {
          pos = riff + 4;
          continue;
        }
        let cursor = riff + 12;
        const limit = allowPartial ? buf.length : Math.min(buf.length, riff + totalSize);
        let fmt = null;
        let dataInfo = null;
        while (cursor + 8 <= limit) {
          const id = buf.toString('ascii', cursor, cursor + 4);
          const chunkSize = buf.readUInt32LE(cursor + 4);
          const payloadStart = cursor + 8;
          if (id === 'fmt ' && chunkSize >= 16) {
            if (payloadStart + 16 > buf.length) {
              return allowPartial ? { needFull: true } : null;
            }
            fmt = {
              audioFormat: buf.readUInt16LE(payloadStart),
              channels: buf.readUInt16LE(payloadStart + 2),
              sampleRate: buf.readUInt32LE(payloadStart + 4),
              byteRate: buf.readUInt32LE(payloadStart + 8),
              blockAlign: buf.readUInt16LE(payloadStart + 12),
              bitsPerSample: buf.readUInt16LE(payloadStart + 14),
            };
          } else if (id === 'data') {
            dataInfo = {
              dataOffset: payloadStart,
              dataSize: chunkSize,
            };
          }
          if (fmt && dataInfo) break;
          const next = payloadStart + chunkSize + (chunkSize & 1);
          if (next <= cursor || (allowPartial && next > buf.length)) {
            return allowPartial ? { needFull: true } : null;
          }
          cursor = next;
        }
        if (fmt && dataInfo && fmt.sampleRate > 0 && fmt.channels > 0 && fmt.bitsPerSample > 0) {
          const bytesPerSec = fmt.sampleRate * fmt.channels * (fmt.bitsPerSample / 8);
          const durationSec = bytesPerSec > 0 ? dataInfo.dataSize / bytesPerSec : 0;
          if (allowPartial && riff + totalSize > buf.length) {
            return {
              riffOffset: riff,
              wavSize: totalSize,
              ...fmt,
              ...dataInfo,
              durationSec,
            };
          }
          return {
            riffOffset: riff,
            wavSize: totalSize,
            ...fmt,
            ...dataInfo,
            durationSec,
          };
        }
      }
    }
    pos = riff + 4;
  }
  return null;
}

function readHeaderSlice(filePath, maxBytes = 32768) {
  const fd = fs.openSync(filePath, 'r');
  try {
    const stat = fs.fstatSync(fd);
    const len = Math.min(stat.size, maxBytes);
    const buf = Buffer.allocUnsafe(len);
    const bytesRead = fs.readSync(fd, buf, 0, len, 0);
    return { buf: buf.subarray(0, bytesRead), totalSize: stat.size };
  } finally {
    fs.closeSync(fd);
  }
}

function extractPlayableAudio(filePath) {
  const ext = path.extname(filePath).toLowerCase();
  if (DIRECT_AUDIO_EXTS.has(ext)) {
    const buf = fs.readFileSync(filePath);
    if (ext === '.wav') {
      const info = parseEmbeddedWave(buf, false);
      if (!info) throw new Error(`无效的 WAV 文件: ${filePath}`);
      return { buf: buf.subarray(info.riffOffset, info.riffOffset + info.wavSize), info, mime: 'audio/wav', ext: '.wav' };
    }
    return { buf, info: null, mime: MIME_BY_EXT[ext] || 'application/octet-stream', ext };
  }
  const buf = fs.readFileSync(filePath);
  const info = parseEmbeddedWave(buf, false);
  if (!info) throw new Error(`该 .uasset 中未找到内嵌 PCM WAV 数据: ${filePath}`);
  return {
    buf: buf.subarray(info.riffOffset, info.riffOffset + info.wavSize),
    info,
    mime: 'audio/wav',
    ext: '.wav',
  };
}

function deriveCategory(relPosix) {
  const parts = relPosix.split('/');
  if (parts.length >= 4 && parts[1].toLowerCase() === 'wav') {
    return parts[2];
  }
  if (parts.length >= 3 && parts[1].toLowerCase() === 'cues') {
    return parts[2];
  }
  if (parts.length >= 2) {
    return parts[0];
  }
  return 'Root';
}

function derivePack(relPosix) {
  const parts = relPosix.split('/');
  return parts.length >= 2 ? parts[0] : 'TestAudio';
}

function listBattleUnitDirs() {
  if (!fs.existsSync(BATTLEUNITS_DIR)) return [];
  return fs.readdirSync(BATTLEUNITS_DIR, { withFileTypes: true })
    .filter((d) => d.isDirectory())
    .map((d) => d.name)
    .sort((a, b) => a.localeCompare(b));
}

function scanCatalog() {
  const started = Date.now();
  const items = [];
  const cueCompanions = new Set();
  const unplayable = [];
  const errors = [];

  if (!fs.existsSync(TEST_AUDIO_DIR)) {
    return {
      items: [],
      categories: [],
      cueCount: 0,
      unplayableCount: 0,
      errors: [`目录不存在: ${TEST_AUDIO_DIR}`],
      scanMs: Date.now() - started,
    };
  }

  function walk(dir) {
    const entries = fs.readdirSync(dir, { withFileTypes: true });
    for (const entry of entries) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        walk(full);
        continue;
      }
      const ext = path.extname(entry.name).toLowerCase();
      const rel = toPosix(path.relative(TEST_AUDIO_DIR, full));
      if (ext === '.uasset') {
        try {
          const { buf, totalSize } = readHeaderSlice(full, 32768);
          let info = parseEmbeddedWave(buf, totalSize > buf.length);
          if (info && info.needFull) {
            info = parseEmbeddedWave(fs.readFileSync(full), false);
          }
          if (!info) {
            // 若在 32KB 内未发现 RIFF 且文件小于 16KB（典型 SoundCue 约 4KB），视为 Cue 伴生文件。
            if (totalSize > buf.length) {
              info = parseEmbeddedWave(fs.readFileSync(full), false);
            }
          }
          if (!info) {
            if (rel.includes('/cues/') || entry.name.endsWith('_Cue.uasset')) {
              cueCompanions.add(entry.name.replace(/_Cue\.uasset$/i, '.uasset'));
            } else {
              unplayable.push(rel);
            }
            continue;
          }
          const baseName = path.basename(entry.name, ext);
          items.push({
            rel,
            name: baseName,
            fileName: entry.name,
            pack: derivePack(rel),
            category: deriveCategory(rel),
            sourceType: 'uasset_wav',
            ext: '.wav',
            fileSize: totalSize,
            wavSize: info.wavSize,
            audioFormat: info.audioFormat,
            channels: info.channels,
            sampleRate: info.sampleRate,
            bitsPerSample: info.bitsPerSample,
            durationSec: Number(info.durationSec.toFixed(4)),
            ueTestPath: `/Game/TestAudio/${rel.replace(/\.uasset$/i, '')}`,
          });
        } catch (err) {
          errors.push(`${rel}: ${err.message}`);
        }
      } else if (DIRECT_AUDIO_EXTS.has(ext)) {
        try {
          const stat = fs.statSync(full);
          let info = null;
          if (ext === '.wav') {
            const { buf, totalSize } = readHeaderSlice(full, 32768);
            info = parseEmbeddedWave(buf, totalSize > buf.length);
            if (info && info.needFull) {
              info = parseEmbeddedWave(fs.readFileSync(full), false);
            }
          }
          items.push({
            rel,
            name: path.basename(entry.name, ext),
            fileName: entry.name,
            pack: derivePack(rel),
            category: deriveCategory(rel),
            sourceType: 'direct_' + ext.slice(1),
            ext,
            fileSize: stat.size,
            wavSize: info ? info.wavSize : stat.size,
            audioFormat: info ? info.audioFormat : null,
            channels: info ? info.channels : null,
            sampleRate: info ? info.sampleRate : null,
            bitsPerSample: info ? info.bitsPerSample : null,
            durationSec: info ? Number(info.durationSec.toFixed(4)) : null,
            ueTestPath: null,
          });
        } catch (err) {
          errors.push(`${rel}: ${err.message}`);
        }
      }
    }
  }

  walk(TEST_AUDIO_DIR);

  const manifest = readJsonSafe(MANIFEST_PATH, { entries: [] });
  const adoptedMap = new Map();
  if (Array.isArray(manifest.entries)) {
    for (const e of manifest.entries) {
      if (e && e.sourceRel) {
        const list = adoptedMap.get(e.sourceRel) || [];
        list.push(e);
        adoptedMap.set(e.sourceRel, list);
      }
    }
  }

  const favorites = new Set(readJsonSafe(FAVORITES_PATH, []));
  const categoryCounts = new Map();
  for (const item of items) {
    item.hasCue = cueCompanions.has(item.fileName);
    item.favorite = favorites.has(item.rel);
    item.adopted = adoptedMap.get(item.rel) || [];
    categoryCounts.set(item.category, (categoryCounts.get(item.category) || 0) + 1);
  }

  items.sort((a, b) => a.category.localeCompare(b.category) || a.name.localeCompare(b.name));
  const categories = [...categoryCounts.entries()]
    .map(([name, count]) => ({ name, count }))
    .sort((a, b) => a.name.localeCompare(b.name));

  return {
    items,
    categories,
    cueCount: cueCompanions.size,
    unplayableCount: unplayable.length,
    unplayable: unplayable.slice(0, 20),
    errors,
    scanMs: Date.now() - started,
  };
}

/**
 * 读取 Config/DefaultGame.ini 并检查 TestAudio 打包隔离规则与引用情况。
 */
function checkPackagingGuard() {
  const issues = [];
  let neverCookOk = false;
  let notAlwaysCook = true;
  let notStagedUfs = true;

  if (!fs.existsSync(DEFAULT_GAME_INI)) {
    issues.push(`找不到配置文件: ${DEFAULT_GAME_INI}`);
  } else {
    const iniText = fs.readFileSync(DEFAULT_GAME_INI, 'utf8');
    const lines = iniText.split(/\r?\n/);
    for (const raw of lines) {
      const line = raw.trim();
      if (/^\+DirectoriesToNeverCook=\(\s*Path="\/Game\/TestAudio"\s*\)$/i.test(line)) {
        neverCookOk = true;
      }
      if (/DirectoriesToAlwaysCook/i.test(line) && /TestAudio/i.test(line)) {
        notAlwaysCook = false;
        issues.push(`DefaultGame.ini 中 TestAudio 出现在 DirectoriesToAlwaysCook: ${line}`);
      }
      if (/DirectoriesToAlwaysStageAsUFS/i.test(line) && /TestAudio/i.test(line)) {
        notStagedUfs = false;
        issues.push(`DefaultGame.ini 中 TestAudio 出现在 DirectoriesToAlwaysStageAsUFS: ${line}`);
      }
    }
    if (!neverCookOk) {
      issues.push(`DefaultGame.ini 缺少: ${NEVER_COOK_LINE}`);
    }
  }

  const references = [];
  const needle1 = Buffer.from('TestAudio');
  const needle2 = Buffer.from('Strategy_Game_Sound_Pack');
  const scanRoots = [
    path.join(PROJECT_DIR, 'Content', 'A'),
    path.join(PROJECT_DIR, 'Content', 'B'),
    path.join(PROJECT_DIR, 'Source'),
    path.join(PROJECT_DIR, 'Config'),
  ];

  function scanRefs(dir) {
    if (!fs.existsSync(dir)) return;
    for (const entry of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, entry.name);
      if (entry.isDirectory()) {
        scanRefs(full);
        continue;
      }
      const isDefaultGameIni = path.resolve(full) === path.resolve(DEFAULT_GAME_INI);
      if (isDefaultGameIni) {
        const text = fs.readFileSync(full, 'utf8');
        const lines = text.split(/\r?\n/);
        lines.forEach((line, idx) => {
          if (/^\s*\+DirectoriesToNeverCook=\(\s*Path="\/Game\/TestAudio"\s*\)\s*$/i.test(line)) {
            return;
          }
          if (line.includes('TestAudio') || line.includes('Strategy_Game_Sound_Pack')) {
            references.push(`${toPosix(path.relative(PROJECT_DIR, full))}:${idx + 1}`);
          }
        });
        continue;
      }
      const buf = fs.readFileSync(full);
      if (buf.includes(needle1) || buf.includes(needle2)) {
        references.push(toPosix(path.relative(PROJECT_DIR, full)));
      }
    }
  }

  for (const root of scanRoots) scanRefs(root);
  if (references.length > 0) {
    issues.push(`发现 ${references.length} 处对 TestAudio 的直接引用: ${references.slice(0, 10).join(', ')}`);
  }

  return {
    ok: issues.length === 0,
    neverCookOk,
    notAlwaysCook,
    notStagedUfs,
    referenceCount: references.length,
    references,
    issues,
  };
}

/**
 * 纯 JS PCM16 重采样（Blackman 窗 sinc 插值）与单声道下混，输出标准 44 字节头 PCM16 WAV。
 */
function convertWaveToCanonicalPcm16(wavBuf, options) {
  const info = parseEmbeddedWave(wavBuf, false);
  if (!info) throw new Error('无法解析 WAV 数据');
  if (info.audioFormat !== 1 || info.bitsPerSample !== 16) {
    throw new Error(`当前仅支持 PCM16 WAV 自动转换（检测到 format=${info.audioFormat}, bits=${info.bitsPerSample}）`);
  }
  const srcChannels = info.channels;
  const srcRate = info.sampleRate;
  if (srcChannels !== 1 && srcChannels !== 2) {
    throw new Error(`不支持的声道数: ${srcChannels}`);
  }
  const frameSize = srcChannels * 2;
  const dataEnd = Math.min(wavBuf.length, info.dataOffset + info.dataSize);
  const srcFrames = Math.floor((dataEnd - info.dataOffset) / frameSize);
  if (srcFrames <= 0) throw new Error('WAV 音频采样帧为空');

  const srcFloat = [];
  for (let c = 0; c < srcChannels; c++) srcFloat.push(new Float32Array(srcFrames));
  for (let i = 0; i < srcFrames; i++) {
    const base = info.dataOffset + i * frameSize;
    for (let c = 0; c < srcChannels; c++) {
      srcFloat[c][i] = wavBuf.readInt16LE(base + c * 2) / 32768.0;
    }
  }

  let workChannels;
  if (options.mono && srcChannels === 2) {
    const mono = new Float32Array(srcFrames);
    const L = srcFloat[0];
    const R = srcFloat[1];
    for (let i = 0; i < srcFrames; i++) mono[i] = 0.5 * (L[i] + R[i]);
    workChannels = [mono];
  } else {
    workChannels = srcFloat;
  }

  const dstRate = Number(options.sampleRate) || srcRate;
  let outChannels;
  if (dstRate === srcRate) {
    outChannels = workChannels;
  } else {
    const ratio = dstRate / srcRate;
    const dstFrames = Math.max(1, Math.round(srcFrames * ratio));
    const cutoff = Math.min(1.0, ratio);
    const M = 16; // Blackman 窗 sinc 半宽
    outChannels = workChannels.map((src) => {
      const dst = new Float32Array(dstFrames);
      const maxIdx = src.length - 1;
      for (let n = 0; n < dstFrames; n++) {
        const pos = n / ratio;
        const center = Math.floor(pos);
        let acc = 0;
        let wsum = 0;
        for (let k = -M; k <= M; k++) {
          const idx = center + k;
          if (idx < 0 || idx > maxIdx) continue;
          const x = pos - idx;
          const sincArg = x * cutoff;
          const sinc = Math.abs(sincArg) < 1e-8 ? 1.0 : Math.sin(Math.PI * sincArg) / (Math.PI * sincArg);
          const u = (x + M) / (2 * M);
          const win = (u >= 0 && u <= 1)
            ? (0.42 - 0.5 * Math.cos(2 * Math.PI * u) + 0.08 * Math.cos(4 * Math.PI * u))
            : 0;
          const w = sinc * win * cutoff;
          acc += src[idx] * w;
          wsum += w;
        }
        dst[n] = wsum > 1e-8 ? acc / wsum : src[Math.max(0, Math.min(maxIdx, center))];
      }
      return dst;
    });
  }

  const dstChannelCount = outChannels.length;
  const dstFrames = outChannels[0].length;
  const dataBytes = dstFrames * dstChannelCount * 2;
  const out = Buffer.allocUnsafe(44 + dataBytes);
  out.write('RIFF', 0, 'ascii');
  out.writeUInt32LE(36 + dataBytes, 4);
  out.write('WAVE', 8, 'ascii');
  out.write('fmt ', 12, 'ascii');
  out.writeUInt32LE(16, 16);
  out.writeUInt16LE(1, 20);
  out.writeUInt16LE(dstChannelCount, 22);
  out.writeUInt32LE(dstRate, 24);
  out.writeUInt32LE(dstRate * dstChannelCount * 2, 28);
  out.writeUInt16LE(dstChannelCount * 2, 32);
  out.writeUInt16LE(16, 34);
  out.write('data', 36, 'ascii');
  out.writeUInt32LE(dataBytes, 40);

  let offset = 44;
  for (let i = 0; i < dstFrames; i++) {
    for (let c = 0; c < dstChannelCount; c++) {
      let v = Math.round(outChannels[c][i] * 32767.0);
      if (v > 32767) v = 32767;
      else if (v < -32768) v = -32768;
      out.writeInt16LE(v, offset);
      offset += 2;
    }
  }

  return {
    wavBuf: out,
    channels: dstChannelCount,
    sampleRate: dstRate,
    durationSec: dstFrames / dstRate,
    bytes: out.length,
  };
}

function sanitizeAssetName(raw) {
  const cleaned = String(raw || '')
    .trim()
    .replace(/\.uasset$/i, '')
    .replace(/[^a-zA-Z0-9_]/g, '_')
    .replace(/_+/g, '_')
    .replace(/^_+|_+$/g, '');
  return cleaned;
}

function resolveNormativeTarget(params) {
  const category = String(params.category || '').trim();
  if (!['battle_sfx', 'building_sfx', 'ui_sfx', 'battleunit', 'music'].includes(category)) {
    throw new Error(`不支持的目标规范分类: ${category}`);
  }

  if (category === 'battle_sfx' || category === 'building_sfx') {
    const name = sanitizeAssetName(params.name);
    if (!name || !/^[a-zA-Z0-9_]+$/.test(name)) {
      throw new Error(`${category} 资产名只能包含字母、数字、下划线`);
    }
    const building = category === 'building_sfx';
    const folder = building ? 'buildings/CommonWav' : 'battle_sfx';
    const destFolder = `/Game/B/${folder}`;
    const archive = building ? path.join(ADOPTED_DIR, category) : ART_SOURCE_BATTLE_SFX;
    return {
      category,
      unitDir: null,
      targetName: name,
      destFolder,
      cookDir: destFolder,
      assetName: name,
      uePath: `${destFolder}/${name}.${name}`,
      uassetPath: path.join(CONTENT_B_DIR, folder, `${name}.uasset`),
      wavPath: path.join(archive, `${name}.wav`),
    };
  }

  if (category === 'ui_sfx') {
    const name = sanitizeAssetName(params.name);
    if (!name || !/^[a-zA-Z0-9_]+$/.test(name)) {
      throw new Error('ui_sfx 资产名只能包含字母、数字、下划线');
    }
    return {
      category,
      unitDir: null,
      targetName: name,
      destFolder: '/Game/B/ui/sfx',
      cookDir: '/Game/B/ui/sfx',
      assetName: name,
      uePath: `/Game/B/ui/sfx/${name}.${name}`,
      uassetPath: path.join(CONTENT_B_DIR, 'ui', 'sfx', `${name}.uasset`),
      wavPath: path.join(ADOPTED_DIR, 'ui_sfx', `${name}.wav`),
    };
  }

  if (category === 'music') {
    const name = sanitizeAssetName(params.name);
    if (!name || !/^[a-zA-Z0-9_]+$/.test(name)) {
      throw new Error('music 资产名只能包含字母、数字、下划线');
    }
    return {
      category,
      unitDir: null,
      targetName: name,
      destFolder: '/Game/B/music',
      cookDir: '/Game/B/music',
      assetName: name,
      uePath: `/Game/B/music/${name}.${name}`,
      uassetPath: path.join(CONTENT_B_DIR, 'music', `${name}.uasset`),
      wavPath: path.join(ADOPTED_DIR, 'music', `${name}.wav`),
    };
  }

  // battleunit
  const unitDir = String(params.unitDir || '').trim();
  if (!unitDir || !/^[a-z0-9_]+$/.test(unitDir)) {
    throw new Error('兵种目录名格式不正确（仅允许小写字母、数字、下划线）');
  }
  const unitFull = path.join(BATTLEUNITS_DIR, unitDir);
  if (!fs.existsSync(unitFull) || !fs.statSync(unitFull).isDirectory()) {
    throw new Error(`找不到兵种目录: Content/B/battleunits/${unitDir}`);
  }
  const actionRaw = String(params.name || '').trim().replace(/\\/g, '/').replace(/^\/+|\/+$/g, '').replace(/\.uasset$/i, '');
  const segments = actionRaw.split('/');
  if (segments.length < 1 || segments.length > 2 || segments.some((s) => !/^[a-zA-Z0-9_]+$/.test(s))) {
    throw new Error('兵种动作路径只支持如 idle / run / attack / attack2 / skill/skill5');
  }
  const assetName = segments[segments.length - 1];
  const subDir = segments.length === 2 ? `/${segments[0]}` : '';
  const destFolder = `/Game/B/battleunits/${unitDir}/sfx${subDir}`;
  const cookDir = `/Game/B/battleunits/${unitDir}/sfx`;
  const relActionPosix = segments.join('/');
  return {
    category,
    unitDir,
    targetName: relActionPosix,
    destFolder,
    cookDir,
    assetName,
    uePath: `${destFolder}/${assetName}.${assetName}`,
    uassetPath: path.join(BATTLEUNITS_DIR, unitDir, 'sfx', ...segments) + '.uasset',
    wavPath: path.join(ADOPTED_DIR, 'battleunits', unitDir, 'sfx', ...segments) + '.wav',
  };
}

function defaultFormatFor(category, targetName) {
  if (category === 'music') {
    return { mono: false, sampleRate: 48000, looping: true, forceInlinePcm: false, binkMusic: true };
  }
  if (category === 'ui_sfx') {
    return { mono: true, sampleRate: 32000, looping: false, forceInlinePcm: false, binkMusic: false };
  }
  if (category === 'battleunit') {
    const base = String(targetName || '').split('/').pop() || '';
    const sr = base.startsWith('attack') ? 32000 : 24000;
    return { mono: true, sampleRate: sr, looping: false, forceInlinePcm: false, binkMusic: false };
  }
  return { mono: true, sampleRate: 24000, looping: false, forceInlinePcm: false, binkMusic: false };
}

function ensureCookDirectoryInIni(cookDir) {
  const entry = `+DirectoriesToAlwaysCook=(Path="${cookDir}")`;
  const raw = fs.readFileSync(DEFAULT_GAME_INI, 'utf8');
  const eol = raw.includes('\r\n') ? '\r\n' : '\n';
  const lines = raw.split(/\r?\n/);
  if (lines.some((l) => l.trim().toLowerCase() === entry.toLowerCase())) {
    return { updated: false, entry };
  }
  let insertAt = -1;
  for (let i = 0; i < lines.length; i++) {
    if (lines[i].trim().startsWith('+DirectoriesToAlwaysCook=')) {
      insertAt = i;
    }
  }
  if (insertAt >= 0) {
    lines.splice(insertAt + 1, 0, entry);
  } else {
    const secIdx = lines.findIndex((l) => l.trim() === '[/Script/UnrealEd.ProjectPackagingSettings]');
    if (secIdx >= 0) {
      lines.splice(secIdx + 1, 0, entry);
    } else {
      lines.push('', '[/Script/UnrealEd.ProjectPackagingSettings]', entry);
    }
  }
  fs.writeFileSync(DEFAULT_GAME_INI, lines.join(eol), 'utf8');
  return { updated: true, entry };
}

function isCookDirRegistered(cookDir) {
  if (!fs.existsSync(DEFAULT_GAME_INI)) return false;
  const entry = `+DirectoriesToAlwaysCook=(Path="${cookDir}")`.toLowerCase();
  return fs.readFileSync(DEFAULT_GAME_INI, 'utf8')
    .split(/\r?\n/)
    .some((l) => l.trim().toLowerCase() === entry);
}

function isUnrealEditorRunning() {
  if (process.platform !== 'win32') return false;
  try {
    const res = spawnSync('tasklist', ['/FI', 'IMAGENAME eq UnrealEditor.exe', '/NH'], {
      encoding: 'utf8',
      windowsHide: true,
    });
    return (res.stdout || '').toLowerCase().includes('unrealeditor.exe');
  } catch {
    return false;
  }
}

function runUeImport(job, logPath) {
  const ueCmd = resolveUeCmd();
  if (!ueCmd) {
    return Promise.reject(new Error('找不到 UnrealEditor-Cmd.exe，请设置 UE_EDITOR_CMD 或 UE_ENGINE_DIR 环境变量'));
  }
  ensureDir(JOBS_DIR);
  ensureDir(LOGS_DIR);
  const stamp = new Date().toISOString().replace(/[:.]/g, '-');
  const jobPath = path.join(JOBS_DIR, `job-${stamp}-${Math.random().toString(36).slice(2, 7)}.json`);
  fs.writeFileSync(jobPath, JSON.stringify(job, null, 2), 'utf8');

  const args = [
    UPROJECT_PATH,
    '-run=pythonscript',
    `-script=${IMPORT_SCRIPT}`,
    `-ZAudioJob=${jobPath}`,
    '-EnablePlugins=PythonScriptPlugin',
    '-unattended',
    '-NoSplash',
    '-NoP4',
    '-NoLiveCoding',
    '-NoSaveConfig',
    '-NullRHI',
    '-nosound',
    `-abslog=${logPath}`,
  ];

  return new Promise((resolve, reject) => {
    const proc = spawn(ueCmd, args, {
      cwd: PROJECT_DIR,
      windowsHide: true,
      shell: false,
      stdio: 'ignore',
    });
    proc.on('error', (err) => reject(new Error(`启动 UnrealEditor-Cmd 失败: ${err.message}`)));
    proc.on('close', (code) => {
      let logText = '';
      if (fs.existsSync(logPath)) {
        try {
          logText = fs.readFileSync(logPath, 'utf8');
        } catch {}
      }
      const sentinel = `TestAudio imported ${job.dest_folder}/${job.asset_name}.${job.asset_name}`;
      if (code !== 0 || !logText.includes(sentinel)) {
        const errorLines = logText
          .split(/\r?\n/)
          .filter((l) => /Error:|Exception|Traceback|RuntimeError|ValueError|FileNotFoundError|TestAudio imported/i.test(l))
          .slice(-15)
          .join('\n');
        reject(new Error(`UE 后台导入失败 (exit=${code})，日志: ${logPath}\n${errorLines}`));
        return;
      }
      const matchedLine = logText.split(/\r?\n/).find((l) => l.includes(sentinel)) || sentinel;
      resolve({ exitCode: code, logPath, jobPath, sentinelLine: matchedLine.trim() });
    });
  });
}

async function adoptAudioAsset(params) {
  const { full, rel } = resolveTestAudioPath(params.sourceRel);
  const target = resolveNormativeTarget({
    category: params.category,
    unitDir: params.unitDir,
    name: params.name,
  });

  const overwrite = Boolean(params.overwrite);
  if (fs.existsSync(target.uassetPath) && !overwrite) {
    const err = new Error(`目标资产已存在: ${toPosix(path.relative(PROJECT_DIR, target.uassetPath))}。如需覆盖请勾选“覆盖已有资产”。`);
    err.statusCode = 409;
    throw err;
  }

  const defaults = defaultFormatFor(target.category, target.targetName);
  const opts = {
    mono: params.mono !== undefined ? Boolean(params.mono) : defaults.mono,
    sampleRate: params.sampleRate !== undefined && Number(params.sampleRate) > 0 ? Number(params.sampleRate) : defaults.sampleRate,
    looping: params.looping !== undefined ? Boolean(params.looping) : defaults.looping,
    forceInlinePcm: params.forceInlinePcm !== undefined ? Boolean(params.forceInlinePcm) : defaults.forceInlinePcm,
    binkMusic: params.binkMusic !== undefined ? Boolean(params.binkMusic) : defaults.binkMusic,
  };

  const extracted = extractPlayableAudio(full);
  if (extracted.ext !== '.wav') {
    throw new Error(`当前后台自动导入仅支持 WAV/内嵌 WAV 的 .uasset，暂不支持 ${extracted.ext}`);
  }

  const converted = convertWaveToCanonicalPcm16(extracted.buf, {
    mono: opts.mono,
    sampleRate: opts.sampleRate,
  });

  ensureDir(path.dirname(target.wavPath));
  fs.writeFileSync(target.wavPath, converted.wavBuf);

  const stamp = new Date().toISOString().replace(/[:.]/g, '-');
  const logPath = path.join(LOGS_DIR, `ImportTestAudio-${stamp}.log`);
  const job = {
    wav_path: target.wavPath,
    dest_folder: target.destFolder,
    asset_name: target.assetName,
    expected_channels: converted.channels,
    looping: opts.looping,
    force_inline_pcm: opts.forceInlinePcm,
    bink_music: opts.binkMusic,
  };

  const importResult = await runUeImport(job, logPath);
  if (!fs.existsSync(target.uassetPath)) {
    throw new Error(`导入日志显示完成但磁盘未找到目标资产: ${target.uassetPath}`);
  }

  const cookResult = ensureCookDirectoryInIni(target.cookDir);
  const manifest = readJsonSafe(MANIFEST_PATH, { entries: [] });
  if (!Array.isArray(manifest.entries)) manifest.entries = [];

  const uassetRel = toPosix(path.relative(PROJECT_DIR, target.uassetPath));
  const wavRel = toPosix(path.relative(PROJECT_DIR, target.wavPath));
  const entry = {
    sourceRel: rel,
    category: target.category,
    unitDir: target.unitDir,
    targetName: target.targetName,
    uePath: target.uePath,
    uassetRel,
    wavRel,
    channels: converted.channels,
    sampleRate: converted.sampleRate,
    durationSec: Number(converted.durationSec.toFixed(4)),
    wavBytes: converted.bytes,
    uassetBytes: fs.statSync(target.uassetPath).size,
    looping: opts.looping,
    forceInlinePcm: opts.forceInlinePcm,
    binkMusic: opts.binkMusic,
    adoptedAt: new Date().toISOString(),
  };

  const existingIdx = manifest.entries.findIndex((e) => e.uePath === entry.uePath);
  if (existingIdx >= 0) manifest.entries[existingIdx] = entry;
  else manifest.entries.push(entry);
  writeJson(MANIFEST_PATH, manifest);

  const editorRunning = isUnrealEditorRunning();
  return {
    ok: true,
    entry,
    cookDir: target.cookDir,
    cookIniUpdated: cookResult.updated,
    cookIniLine: cookResult.entry,
    logPath: toPosix(path.relative(PROJECT_DIR, importResult.logPath)),
    sentinelLine: importResult.sentinelLine,
    editorRunning,
    editorNote: editorRunning
      ? '检测到 UnrealEditor 正在运行：资产已通过后台进程保存到磁盘，未操控编辑器窗口。请在内容浏览器需要刷新时手动查看或重开会话核对。'
      : '资产已保存到磁盘，下次打开编辑器或打包时直接生效。',
  };
}

function validateFrontendHtml() {
  if (!fs.existsSync(HTML_PATH)) {
    return { ok: false, scriptCount: 0, issues: ['找不到前端页面文件: ' + HTML_PATH] };
  }
  const html = fs.readFileSync(HTML_PATH, 'utf8');
  const matches = [...html.matchAll(/<script[^>]*>([\s\S]*?)<\/script>/gi)];
  const issues = [];
  if (matches.length === 0) {
    issues.push('前端页面缺少 <script> 脚本块');
  }
  matches.forEach((m, idx) => {
    try {
      new vm.Script(m[1], { filename: 'test_audio_browser.html#script' + idx });
    } catch (err) {
      issues.push('前端脚本 #' + idx + ' 语法错误: ' + err.message);
    }
  });
  return { ok: issues.length === 0, scriptCount: matches.length, issues };
}

function readRequestBody(req) {
  return new Promise((resolve, reject) => {
    const chunks = [];
    req.on('data', (c) => chunks.push(c));
    req.on('end', () => resolve(Buffer.concat(chunks).toString('utf8')));
    req.on('error', reject);
  });
}

function sendJson(res, status, obj) {
  const body = JSON.stringify(obj);
  res.writeHead(status, {
    'Content-Type': 'application/json; charset=utf-8',
    'Content-Length': Buffer.byteLength(body),
    'Cache-Control': 'no-store',
  });
  res.end(body);
}

function collectExistingTargets() {
  const list = [];
  const roots = [
    path.join(CONTENT_B_DIR, 'battle_sfx'),
    path.join(CONTENT_B_DIR, 'buildings', 'CommonWav'),
    path.join(CONTENT_B_DIR, 'ui', 'sfx'),
    path.join(CONTENT_B_DIR, 'music'),
  ];
  function walk(dir) {
    if (!fs.existsSync(dir)) return;
    for (const e of fs.readdirSync(dir, { withFileTypes: true })) {
      const full = path.join(dir, e.name);
      if (e.isDirectory()) walk(full);
      else if (e.name.toLowerCase().endsWith('.uasset')) {
        list.push(toPosix(path.relative(PROJECT_DIR, full)));
      }
    }
  }
  roots.forEach(walk);
  if (fs.existsSync(BATTLEUNITS_DIR)) {
    for (const u of fs.readdirSync(BATTLEUNITS_DIR, { withFileTypes: true })) {
      if (u.isDirectory()) walk(path.join(BATTLEUNITS_DIR, u.name, 'sfx'));
    }
  }
  return list;
}

function collectCookDirs() {
  if (!fs.existsSync(DEFAULT_GAME_INI)) return [];
  const out = [];
  for (const raw of fs.readFileSync(DEFAULT_GAME_INI, 'utf8').split(/\r?\n/)) {
    const m = raw.trim().match(/^\+DirectoriesToAlwaysCook=\(\s*Path="([^"]+)"\s*\)$/i);
    if (m) out.push(m[1]);
  }
  return out;
}

function startServer(options) {
  let cachedCatalog = scanCatalog();
  let cachedGuard = checkPackagingGuard();

  const server = http.createServer(async (req, res) => {
    try {
      const url = new URL(req.url || '/', 'http://127.0.0.1');
      if (req.method === 'GET' && url.pathname === '/') {
        const html = fs.readFileSync(HTML_PATH, 'utf8');
        res.writeHead(200, {
          'Content-Type': 'text/html; charset=utf-8',
          'Content-Length': Buffer.byteLength(html),
          'Cache-Control': 'no-store',
        });
        res.end(html);
        return;
      }

      if (req.method === 'GET' && url.pathname === '/api/catalog') {
        sendJson(res, 200, {
          ...cachedCatalog,
          guard: cachedGuard,
          battleUnits: listBattleUnitDirs(),
          cookDirs: collectCookDirs(),
          existingTargets: collectExistingTargets(),
        });
        return;
      }

      if (req.method === 'POST' && url.pathname === '/api/rescan') {
        cachedCatalog = scanCatalog();
        cachedGuard = checkPackagingGuard();
        sendJson(res, 200, {
          ...cachedCatalog,
          guard: cachedGuard,
          battleUnits: listBattleUnitDirs(),
          cookDirs: collectCookDirs(),
          existingTargets: collectExistingTargets(),
        });
        return;
      }

      if (req.method === 'GET' && url.pathname === '/api/audio') {
        const rel = url.searchParams.get('rel') || '';
        const { full } = resolveTestAudioPath(rel);
        const { buf, mime } = extractPlayableAudio(full);
        const total = buf.length;
        const range = req.headers.range;
        if (range) {
          const m = String(range).match(/^bytes=(\d*)-(\d*)$/);
          if (m) {
            const start = m[1] ? parseInt(m[1], 10) : 0;
            const end = m[2] ? Math.min(total - 1, parseInt(m[2], 10)) : total - 1;
            if (start >= 0 && start <= end && end < total) {
              const slice = buf.subarray(start, end + 1);
              res.writeHead(206, {
                'Content-Type': mime,
                'Content-Range': `bytes ${start}-${end}/${total}`,
                'Accept-Ranges': 'bytes',
                'Content-Length': slice.length,
                'Cache-Control': 'no-store',
              });
              res.end(slice);
              return;
            }
          }
        }
        res.writeHead(200, {
          'Content-Type': mime,
          'Accept-Ranges': 'bytes',
          'Content-Length': total,
          'Cache-Control': 'no-store',
        });
        res.end(buf);
        return;
      }

      if (req.method === 'POST' && url.pathname === '/api/favorites') {
        const body = JSON.parse((await readRequestBody(req)) || '{}');
        const { rel } = resolveTestAudioPath(body.rel);
        const favs = new Set(readJsonSafe(FAVORITES_PATH, []));
        if (body.favorite) favs.add(rel);
        else favs.delete(rel);
        writeJson(FAVORITES_PATH, [...favs].sort());
        for (const item of cachedCatalog.items) {
          if (item.rel === rel) item.favorite = favs.has(rel);
        }
        sendJson(res, 200, { ok: true, count: favs.size });
        return;
      }

      if (req.method === 'POST' && url.pathname === '/api/adopt') {
        const body = JSON.parse((await readRequestBody(req)) || '{}');
        const result = await adoptAudioAsset(body);
        cachedCatalog = scanCatalog();
        cachedGuard = checkPackagingGuard();
        sendJson(res, 200, result);
        return;
      }

      sendJson(res, 404, { error: 'Not Found' });
    } catch (err) {
      const code = err.statusCode || 500;
      sendJson(res, code, { error: err.message || String(err) });
    }
  });

  function tryListen(port, attemptsLeft) {
    server.once('error', (err) => {
      if (err.code === 'EADDRINUSE' && attemptsLeft > 0) {
        tryListen(port + 1, attemptsLeft - 1);
      } else {
        console.error('启动服务失败:', err.message);
        process.exit(1);
      }
    });
    server.listen(port, '127.0.0.1', () => {
      const addr = server.address();
      const url = `http://127.0.0.1:${addr.port}/`;
      console.log('====================================================');
      console.log(`TestAudio 试听与规范入库工具已启动: ${url}`);
      console.log(`可试听音频: ${cachedCatalog.items.length} 条 | 分类: ${cachedCatalog.categories.length} | 跳过 Cue: ${cachedCatalog.cueCount}`);
      console.log(`打包隔离检查: ${cachedGuard.ok ? '通过 (NeverCook /Game/TestAudio, 零直接引用)' : '未通过! ' + cachedGuard.issues.join(' | ')}`);
      console.log('按 Ctrl+C 停止服务。');
      console.log('====================================================');
      if (!options.noOpen) {
        if (process.platform === 'win32') {
          spawn('cmd', ['/c', 'start', '', url], { detached: true, stdio: 'ignore', windowsHide: true }).unref();
        } else if (process.platform === 'darwin') {
          spawn('open', [url], { detached: true, stdio: 'ignore' }).unref();
        }
      }
    });
  }

  tryListen(options.port, 15);
}

function parseCliArgs(argv) {
  const opts = {
    mode: 'serve',
    port: 48721,
    noOpen: false,
    adopt: {},
  };
  for (let i = 0; i < argv.length; i++) {
    const a = argv[i];
    if (a === '--check') opts.mode = 'check';
    else if (a === '--no-open') opts.noOpen = true;
    else if (a === '--port' && argv[i + 1]) opts.port = parseInt(argv[++i], 10) || 48721;
    else if (a === '--adopt' && argv[i + 1]) { opts.mode = 'adopt'; opts.adopt.sourceRel = argv[++i]; }
    else if (a === '--category' && argv[i + 1]) opts.adopt.category = argv[++i];
    else if (a === '--unit' && argv[i + 1]) opts.adopt.unitDir = argv[++i];
    else if (a === '--name' && argv[i + 1]) opts.adopt.name = argv[++i];
    else if (a === '--mono') opts.adopt.mono = true;
    else if (a === '--keep-channels') opts.adopt.mono = false;
    else if (a === '--rate' && argv[i + 1]) opts.adopt.sampleRate = parseInt(argv[++i], 10);
    else if (a === '--loop') opts.adopt.looping = true;
    else if (a === '--force-inline') opts.adopt.forceInlinePcm = true;
    else if (a === '--bink') opts.adopt.binkMusic = true;
    else if (a === '--overwrite') opts.adopt.overwrite = true;
    else if (a === '--help' || a === '-h') opts.mode = 'help';
  }
  return opts;
}

async function main() {
  const opts = parseCliArgs(process.argv.slice(2));
  if (opts.mode === 'help') {
    console.log('用法: node Tools/test_audio_browser.cjs [--port 48721] [--no-open] [--check]');
    console.log('CLI入库: node Tools/test_audio_browser.cjs --adopt <rel> --category <battle_sfx|building_sfx|ui_sfx|battleunit|music> [--unit <dir>] --name <name> [--mono|--keep-channels] [--rate <hz>] [--loop] [--force-inline] [--bink] [--overwrite]');
    return;
  }

  if (opts.mode === 'check') {
    const guard = checkPackagingGuard();
    const cat = scanCatalog();
    const frontend = validateFrontendHtml();
    console.log(JSON.stringify({
      guard,
      frontend,
      catalog: {
        playableCount: cat.items.length,
        categoryCount: cat.categories.length,
        categories: cat.categories,
        cueCount: cat.cueCount,
        unplayableCount: cat.unplayableCount,
        errorCount: cat.errors.length,
        scanMs: cat.scanMs,
      },
      ueCmd: resolveUeCmd(),
    }, null, 2));
    if (!guard.ok || !frontend.ok || cat.errors.length > 0) {
      process.exit(1);
    }
    return;
  }

  if (opts.mode === 'adopt') {
    if (!opts.adopt.sourceRel || !opts.adopt.category || !opts.adopt.name) {
      console.error('缺少必需参数：--adopt <rel> --category <...> --name <...>');
      process.exit(1);
    }
    const result = await adoptAudioAsset(opts.adopt);
    console.log(JSON.stringify(result, null, 2));
    return;
  }

  startServer(opts);
}

main().catch((err) => {
  console.error(err.message || err);
  process.exit(1);
});
