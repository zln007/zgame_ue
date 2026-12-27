"""Import the four stock UI sounds, or one registered WAV with -ZUICue=<name>."""
from pathlib import Path
import re
import wave

import unreal

project = Path(__file__).resolve().parents[1]
source = project.parents[2] / 'SrcTexture/ui/sfx/registered'
folder = '/Game/B/ui/sfx'
cues = ['click', 'confirm', 'cancel', 'card']
selectors = [arg for arg in unreal.SystemLibrary.get_command_line().split()
             if arg.lower().startswith('-zuicue')]
if selectors:
    key, _, name = selectors[0].partition('=')
    if (len(selectors) != 1 or key.lower() != '-zuicue' or
            not re.fullmatch(r'[a-zA-Z0-9_]{1,64}', name) or
            name + '.wav' not in {p.name for p in source.glob('*.wav') if p.is_file()}):
        raise ValueError(f'Expected one -ZUICue=<registered WAV name without extension>, got {selectors}')
    cues = [name]
tools = unreal.AssetToolsHelpers.get_asset_tools()

for cue in cues:
    file = source / (cue + '.wav')
    with wave.open(str(file)) as wav:
        if wav.getnchannels() != 1 or wav.getnframes() == 0:
            raise ValueError(f'Expected a non-empty mono WAV: {file}')
        duration = wav.getnframes() / wav.getframerate()
    task = unreal.AssetImportTask()
    task.set_editor_property('automated', True)
    task.set_editor_property('filename', str(file))
    task.set_editor_property('destination_path', folder)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', True)
    tools.import_asset_tasks([task])
    assets = task.get_objects()
    if len(assets) != 1 or not isinstance(assets[0], unreal.SoundWave):
        raise RuntimeError(f'Failed to import {file}')
    sound = assets[0]
    expected_path = f'{folder}/{cue}'
    if (sound.get_path_name().split('.')[0] != expected_path or
            abs(sound.get_editor_property('duration') - duration) > .001 or
            sound.get_editor_property('num_channels') != 1 or
            sound.get_editor_property('looping')):
        raise RuntimeError(f'Unexpected sound format for {cue}: {sound.get_path_name()}')
    unreal.log(f'UI sound imported {sound.get_path_name()} ({duration:.3f} s)')
