"""Import the stereo Castle Siege master as a looping Bink SoundWave."""
from pathlib import Path
import wave

import unreal


project = Path(__file__).resolve().parents[1]
source = project.parents[2] / 'SrcTexture/music/registered/CastleSiege_Battle_Loop.wav'
folder = '/Game/B/music'
with wave.open(str(source)) as wav:
    if (wav.getframerate(), wav.getnchannels(), wav.getsampwidth(), wav.getnframes()) != (48000, 2, 2, 5120000):
        raise RuntimeError(f'Unexpected battle music master or loop length: {source}')
    duration = wav.getnframes() / wav.getframerate()

task = unreal.AssetImportTask()
task.set_editor_property('automated', True)
task.set_editor_property('filename', str(source))
task.set_editor_property('destination_path', folder)
task.set_editor_property('replace_existing', True)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
assets = task.get_objects()
if len(assets) != 1 or not isinstance(assets[0], unreal.SoundWave):
    raise RuntimeError(f'Failed to import {source}')
music = assets[0]
if (music.get_path_name() != f'{folder}/{source.stem}.{source.stem}' or
        music.get_editor_property('num_channels') != 2 or
        abs(music.get_editor_property('duration') - duration) > .00002):
    raise RuntimeError('Unexpected battle music asset or duration')

music.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.BINK_AUDIO)
music.set_editor_property('compression_quality', 80)
music.set_editor_property('looping', True)
if not unreal.EditorAssetLibrary.save_loaded_asset(music, only_if_is_dirty=False):
    raise RuntimeError(f'Failed to save {music.get_path_name()}')
unreal.log(f'Battle music imported {music.get_path_name()} ({duration:.6f} s, Bink 80, loop)')
