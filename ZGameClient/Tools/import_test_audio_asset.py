"""Background UE SoundWave importer for audio adopted from Content/TestAudio.

Invoked by Tools/test_audio_browser.cjs via UnrealEditor-Cmd:
  -run=pythonscript -script="Tools/import_test_audio_asset.py" -ZAudioJob="<job.json>"
"""
import json
from pathlib import Path
import wave

import unreal


def parse_job_path():
    cmd = unreal.SystemLibrary.get_command_line()
    key = '-ZAudioJob='
    idx = cmd.lower().find(key.lower())
    if idx < 0:
        raise ValueError('Missing -ZAudioJob=<path> argument')
    rest = cmd[idx + len(key):].lstrip()
    if rest.startswith('"'):
        end = rest.find('"', 1)
        if end < 0:
            raise ValueError('Unterminated quoted -ZAudioJob path')
        return Path(rest[1:end])
    return Path(rest.split()[0])


def main():
    job_path = parse_job_path()
    job = json.loads(job_path.read_text(encoding='utf-8'))

    wav_path = Path(job['wav_path'])
    dest_folder = str(job['dest_folder']).rstrip('/')
    asset_name = str(job['asset_name'])
    expected_channels = int(job['expected_channels'])
    looping = bool(job.get('looping', False))
    force_inline_pcm = bool(job.get('force_inline_pcm', False))
    bink_music = bool(job.get('bink_music', False))

    if not wav_path.is_file():
        raise FileNotFoundError(f'WAV file not found: {wav_path}')
    if not dest_folder.startswith('/Game/B/'):
        raise ValueError(f'Destination must be under /Game/B/, got: {dest_folder}')

    with wave.open(str(wav_path), 'rb') as wav:
        channels = wav.getnchannels()
        sampwidth = wav.getsampwidth()
        framerate = wav.getframerate()
        nframes = wav.getnframes()
        if channels != expected_channels:
            raise RuntimeError(f'Expected {expected_channels} channel(s), got {channels} in {wav_path}')
        if sampwidth != 2:
            raise RuntimeError(f'Expected PCM16 (sampwidth=2), got {sampwidth} in {wav_path}')
        if framerate <= 0 or nframes <= 0:
            raise RuntimeError(f'Invalid WAV data in {wav_path}')
        duration = nframes / float(framerate)

    task = unreal.AssetImportTask()
    task.set_editor_property('automated', True)
    task.set_editor_property('filename', str(wav_path))
    task.set_editor_property('destination_path', dest_folder)
    task.set_editor_property('destination_name', asset_name)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)

    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    objects = task.get_objects()
    if len(objects) != 1 or not isinstance(objects[0], unreal.SoundWave):
        raise RuntimeError(f'Failed to import SoundWave from {wav_path} (got {len(objects)} object(s))')

    sound = objects[0]
    sound.set_editor_property('looping', looping)
    if force_inline_pcm:
        sound.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
        sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
    elif bink_music:
        sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.BINK_AUDIO)
        sound.set_editor_property('compression_quality', 80)

    if not unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False):
        raise RuntimeError(f'Failed to save asset: {sound.get_path_name()}')

    expected_path = f'{dest_folder}/{asset_name}.{asset_name}'
    actual_path = sound.get_path_name()
    actual_duration = float(sound.get_editor_property('duration'))
    actual_channels = int(sound.get_editor_property('num_channels'))
    actual_looping = bool(sound.get_editor_property('looping'))

    if actual_path != expected_path:
        raise RuntimeError(f'Unexpected asset path: {actual_path} (expected {expected_path})')
    if abs(actual_duration - duration) > 0.005:
        raise RuntimeError(f'Duration mismatch: {actual_duration:.4f}s vs WAV {duration:.4f}s')
    if actual_channels != expected_channels:
        raise RuntimeError(f'Channel mismatch: {actual_channels} vs expected {expected_channels}')
    if actual_looping != looping:
        raise RuntimeError(f'Looping mismatch: {actual_looping} vs expected {looping}')

    unreal.log(
        f'TestAudio imported {actual_path} '
        f'({duration:.3f}s, ch={expected_channels}, sr={framerate}, loop={looping})'
    )


if __name__ == '__main__':
    main()
