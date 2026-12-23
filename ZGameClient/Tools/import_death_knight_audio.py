"""Import registered unit sounds. Select -ZDarkCommander, -ZOniSamurai, -ZYomiGeneral or -ZGrimReaper."""
from pathlib import Path
import wave

import unreal

project = Path(__file__).resolve().parents[1]
args = unreal.SystemLibrary.get_command_line().split()
if '-ZGrimReaper' in args:
    name, unit, actions = '死神', 'grim_reaper', ['attack']
elif '-ZYomiGeneral' in args:
    name, unit, actions = '黄泉将军', 'oni_samurai_v2', ['run', 'attack', 'attack2']
elif '-ZOniSamurai' in args:
    name, unit, actions = '鬼武者', 'oni_samurai', ['attack']
elif '-ZDarkCommander' in args:
    name, unit, actions = '黑暗统领', 'death_knight_v2', ['run', 'attack']
else:
    name, unit, actions = '死亡骑士', 'death_knight', ['idle', 'run', 'attack', 'skill/skill5']
source = project.parents[2] / 'SrcTexture/character2' / name / 'animation_source_registered/sfx'
folder = f'/Game/B/battleunits/{unit}/sfx'
tools = unreal.AssetToolsHelpers.get_asset_tools()

for action in actions:
    file = source / (action + '.wav')
    with wave.open(str(file)) as wav:
        duration = wav.getnframes() / wav.getframerate()
    task = unreal.AssetImportTask()
    task.set_editor_property('automated', True)
    task.set_editor_property('filename', str(file))
    task.set_editor_property('destination_path', (folder + '/' + action).rsplit('/', 1)[0])
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', True)
    tools.import_asset_tasks([task])
    assets = task.get_objects()
    if len(assets) != 1 or not isinstance(assets[0], unreal.SoundWave):
        raise RuntimeError(f'Failed to import {file}')
    sound = assets[0]
    if (sound.get_path_name().split('.')[0] != folder + '/' + action or
            abs(sound.get_editor_property('duration') - duration) > .001 or
            sound.get_editor_property('num_channels') != 1 or sound.get_editor_property('looping')):
        raise RuntimeError(f'Unexpected sound format for {action}')
    unreal.log(f'Unit sound imported {sound.get_path_name()} ({duration:.3f} s)')
