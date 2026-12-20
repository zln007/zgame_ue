"""Register the Oni and Yomi General stereo masters to their UE motion tracks."""
import argparse
import io
import json
from pathlib import Path
import subprocess
import wave

import imageio_ffmpeg
import numpy as np
from scipy.signal import resample_poly


def general(project, check):
    from prepare_death_knight_audio import render
    source = project.parents[2] / 'SrcTexture/character2/黄泉将军'
    clips = json.loads((project / 'Content/B/battleunits/oni_samurai_v2/frames137/animation.json')
                       .read_text())['actions']
    # Foot plants at 120 and 610 ms. Align the two independent metal peaks to 310 ms.
    for key, start, rate, gain in [('run', 700, 24000, .68), ('attack', 455, 32000, 1.05),
                                    ('attack2', 486, 32000, .91)]:
        _, data = render(source, key, clips[key], start, rate, gain)
        file = source / 'animation_source_registered/sfx' / (key + '.wav')
        if file.exists() and file.read_bytes() == data:
            continue
        if check:
            raise ValueError(f'Out of sync: {file}')
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(data)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--check', action='store_true')
    parser.add_argument('--general', action='store_true')
    args = parser.parse_args()
    project = Path(__file__).resolve().parents[1]
    if args.general:
        return general(project, args.check)
    source = project.parents[2] / 'SrcTexture/character2/鬼武者'
    clip = json.loads((project / 'Content/B/battleunits/oni_samurai/frames137/animation.json')
                      .read_text())['actions']['attack']
    master = source / 'attack.mp3'
    raw = subprocess.check_output([imageio_ffmpeg.get_ffmpeg_exe(), '-v', 'error', '-i', str(master),
                                   '-ar', '48000', '-ac', '2', '-f', 'f32le', '-'])
    stereo = np.frombuffer(raw, '<f4').reshape(-1, 2)
    assert np.corrcoef(stereo.T)[0, 1] > .999
    mono = stereo.mean(axis=1, dtype=np.float64)
    peak = int(np.argmax(abs(mono)))
    assert 2090 <= peak / 48 <= 2096, 'Recheck transient in replacement master'
    ms = sum(clip['durationMs'])
    start = peak - 48 * clip['hitTimeMs']
    assert 0 <= start and start + 48 * ms <= len(mono)
    pcm = resample_poly(mono[start:start + 48 * ms], 2, 3, window=('kaiser', 9))
    # The cut enters an existing rush of air. Ease it in and leave headroom for simultaneous swings.
    for edge, length in [(pcm, 28), (pcm[::-1], 32)]:
        edge[:32 * length] *= np.sin(np.linspace(0, np.pi / 2, 32 * length)) ** 2
    pcm *= .48 / max(abs(pcm))
    event = np.argmax(abs(pcm)) / 32
    assert abs(event - clip['hitTimeMs']) < 10, event
    output = io.BytesIO()
    with wave.open(output, 'wb') as wav:
        wav.setparams((1, 2, 32000, 0, 'NONE', 'not compressed'))
        wav.writeframes(np.rint(pcm * 32767).astype('<i2').tobytes())
    file = source / 'animation_source_registered/sfx/attack.wav'
    data = output.getvalue()
    if not file.exists() or file.read_bytes() != data:
        if args.check:
            raise ValueError(f'Out of sync: {file}')
        file.parent.mkdir(parents=True, exist_ok=True)
        file.write_bytes(data)
    print(f'{master.stat().st_size} -> {len(data)} bytes, start {start/48:.2f} ms, '
          f'duration {ms} ms, peak {event:.2f} ms, rms {10*np.log10(np.mean(pcm**2)):.1f} dBFS')


if __name__ == '__main__':
    main()
