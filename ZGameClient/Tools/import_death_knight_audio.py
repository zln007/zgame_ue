"""Import registered unit sounds. Select -ZShieldman, -ZShieldmanAttack, -ZHeavyInfantry, -ZArcher, -ZPikeman, -ZKnight, -ZDarkCommander, -ZOniSamurai, -ZYomiGeneral or -ZGrimReaper."""
from pathlib import Path
import wave

import unreal

project = Path(__file__).resolve().parents[1]
args = unreal.SystemLibrary.get_command_line().split()
if '-ZGrimReaper' in args:
    name, unit, actions = '死神', 'grim_reaper', ['run', 'attack']
elif '-ZShieldman' in args or '-ZShieldmanAttack' in args:
    name, unit = '步兵', 'shieldman'
    actions = ['shieldman_attack'] if '-ZShieldmanAttack' in args else ['run', 'shieldman_attack']
elif '-ZArcher' in args:
    name, unit, actions = '弓箭', 'archer', ['attack']
elif '-ZPikeman' in args:
    name, unit, actions = '枪兵', 'pikeman', ['attack']
elif '-ZHeavyInfantry' in args:
    name, unit, actions = '重装步兵', 'shieldman_v2', ['run', 'attack']
elif '-ZKnight' in args:
    name, unit, actions = '重装骑兵', 'knight', ['attack']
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
    # The original 374 ms swing already peaks at the shieldman's 80 ms contact frame.
    swing = action == 'shieldman_attack'
    file = (project / 'ArtSource/battle_sfx/unit_attacks' if swing else source) / (action + '.wav')
    with wave.open(str(file)) as wav:
        if swing and (wav.getnchannels(), wav.getsampwidth(), wav.getframerate(), wav.getnframes()) != (1, 2, 24000, 8983):
            raise ValueError(f'Unexpected shieldman swing master: {file}')
        duration = wav.getnframes() / wav.getframerate()
    task = unreal.AssetImportTask()
    task.set_editor_property('automated', True)
    task.set_editor_property('filename', str(file))
    task.set_editor_property('destination_path', (folder + '/' + action).rsplit('/', 1)[0])
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', not swing)
    tools.import_asset_tasks([task])
    assets = task.get_objects()
    if len(assets) != 1 or not isinstance(assets[0], unreal.SoundWave):
        raise RuntimeError(f'Failed to import {file}')
    sound = assets[0]
    if swing:
        sound.set_editor_property('looping', False)
        sound.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
        sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
        if not unreal.EditorAssetLibrary.save_loaded_asset(sound):
            raise RuntimeError(f'Failed to save {file}')
    if (sound.get_path_name().split('.')[0] != folder + '/' + action or
            abs(sound.get_editor_property('duration') - duration) > .001 or
            sound.get_editor_property('num_channels') != 1 or sound.get_editor_property('looping')):
        raise RuntimeError(f'Unexpected sound format for {action}')
    unreal.log(f'Unit sound imported {sound.get_path_name()} ({duration:.3f} s)')
