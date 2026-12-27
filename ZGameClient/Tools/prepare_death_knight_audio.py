"""Render registered UE mono cues from unmodified 48 kHz stereo masters."""
import argparse
import json
from pathlib import Path
import io
import math
import wave

import numpy as np
try:
    from scipy.signal import resample_poly
except ImportError:
    def resample_poly(x, up, down, window=('kaiser', 9)):
        g = math.gcd(up, down)
        up //= g
        down //= g
        if up == 1 and down == 1:
            return np.asarray(x, dtype=np.float64).copy()
        beta = float(window[1]) if isinstance(window, tuple) else 9.0
        max_rate = max(up, down)
        f_c = 1.0 / max_rate
        half_len = 10 * max_rate
        ntaps = 2 * half_len + 1
        n = np.arange(ntaps) - half_len
        alpha = (ntaps - 1) / 2.0
        k_win = np.i0(beta * np.sqrt(np.maximum(0.0, 1.0 - ((np.arange(ntaps) - alpha) / alpha) ** 2))) / np.i0(beta)
        h = f_c * np.sinc(f_c * n) * k_win
        h = h / np.sum(h) * up
        x = np.asarray(x, dtype=np.float64)
        n_in = len(x)
        n_out = int(math.ceil(n_in * up / down))
        out = np.zeros(n_out, dtype=np.float64)
        m = np.arange(n_out)
        pos = m * down + half_len
        for r in range(up):
            mask = (pos % up) == r
            if not np.any(mask):
                continue
            pm = pos[mask]
            taps = np.arange(r, ntaps, up)
            idx = (pm[:, None] - taps[None, :]) // up
            valid = (idx >= 0) & (idx < n_in)
            vals = np.where(valid, x[np.clip(idx, 0, n_in - 1)], 0.0)
            out[mask] = vals @ h[taps]
        return out


PROJECT = Path(__file__).resolve().parents[1]


def render(source, action, clip, start_ms, rate, gain):
    src = source / (action.split('/')[0] + '.wav')
    with wave.open(str(src)) as wav:
        assert (wav.getframerate(), wav.getnchannels(), wav.getsampwidth()) == (48000, 2, 2)
        stereo = np.frombuffer(wav.readframes(wav.getnframes()), '<i2').reshape(-1, 2)
    # Detect a changed take before collapsing the stereo field or cutting on a transient.
    assert np.corrcoef(stereo.T)[0, 1] > .999, src
    mono = stereo.mean(axis=1)
    duration = sum(clip['durationMs'])
    take = mono[start_ms * 48:(start_ms + duration) * 48]
    assert 0 < len(take) <= duration * 48
    if clip['loop']:
        assert len(take) == duration * 48
    pcm = resample_poly(take, rate, 48000, window=('kaiser', 9)) * gain
    fade = np.sin(np.linspace(0, np.pi / 2, rate * 6 // 1000)) ** 2
    pcm[:len(fade)] *= fade
    pcm[-len(fade):] *= fade[::-1]
    peak = np.max(np.abs(pcm))
    assert 100 < peak < 32767
    peak_ms = np.argmax(np.abs(pcm)) * 1000 / rate
    event_ms = clip.get('hitTimeMs', clip.get('releaseTimeMs'))
    if event_ms is not None:
        assert abs(peak_ms - event_ms) < 10, (action, peak_ms, event_ms)
    stream = io.BytesIO()
    with wave.open(stream, 'wb') as out:
        out.setparams((1, 2, rate, 0, 'NONE', 'not compressed'))
        out.writeframes(np.rint(pcm).astype('<i2').tobytes())
    data = stream.getvalue()
    print(f'{action}: {len(pcm)*1000/rate:.0f} ms, {rate} Hz, peak {peak_ms:.1f} ms, '
          f'{20*np.log10(peak/32768):.1f} dBFS, {src.stat().st_size} -> {len(data)} bytes')
    return src.stat().st_size, data


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    bank = parser.add_mutually_exclusive_group()
    bank.add_argument('--commander', action='store_true', help='use the advanced rider takes')
    bank.add_argument('--reaper', action='store_true', help='use the reaper glide and scythe strike')
    args = parser.parse_args()
    # Offsets refer to the supplied WAVs, independent of GIF timestamps.
    if args.reaper:
        name, folder = '死神', 'grim_reaper'
        # Quiet loop boundaries at 100..1900 ms (-38.3 dBFS RMS). 1051.5 ms strike transient aligns to 300 ms.
        takes = {'run': (100, 24000, 1.0), 'attack': (751, 32000, .68)}
    elif args.commander:
        name, folder = '黑暗统领', 'death_knight_v2'
        # Hoof transients at 100, 210 and 310 ms. The sword crosses the target at 200 ms.
        takes = {'run': (700, 24000, .26), 'attack': (473, 32000, 1.55)}
    else:
        name, folder = '死亡骑士', 'death_knight'
        takes = {'idle': (0, 24000, .45), 'run': (680, 24000, .38),
                 'attack': (479, 32000, 2.), 'skill/skill5': (1026, 24000, .85)}
    source = PROJECT.parents[2] / 'SrcTexture/character2' / name
    unit = PROJECT / 'ArtSource/battleunits' / folder
    actions = json.loads((unit / 'animation.json').read_text())['actions']
    if 'skill/skill5' in takes:
        actions['skill/skill5'] = json.loads((unit / 'skill/skill5/animation.json').read_text())['clip']
    before, pending = 0, {}
    for action, params in takes.items():
        size, data = render(source, action, actions[action], *params)
        before += size
        pending[source / 'animation_source_registered' / 'sfx' / (action + '.wav')] = data
    for file, data in pending.items():
        if file.exists() and file.read_bytes() == data:
            continue
        if args.check:
            raise ValueError(f'Out of sync: {file}')
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(data)
    after = sum(map(len, pending.values()))
    print(f'{before} -> {after} bytes ({1-after/before:.2%} saved)')


if __name__ == '__main__':
    main()
