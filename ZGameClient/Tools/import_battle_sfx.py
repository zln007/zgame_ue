"""Import shared battlefield SoundWaves, optionally just -ZBattleCue=human_base_hit."""
from pathlib import Path
import wave

import unreal

source = Path(__file__).resolve().parents[1] / 'ArtSource/battle_sfx'
folder = '/Game/B/battle_sfx'
loops = {'cavalry', 'melee', 'blizzard_loop'}
names = ['light', 'armor', 'hooves', 'wings', 'large', *sorted(loops)]
names += [f'{group}_{take}' for group in ('blade', 'heavy', 'arrow', 'magic', 'blast') for take in ('a', 'b')]
names.extend(['human_base_hit', 'human_steel_hit', 'unit_shatter', 'unit_card_pop', 'unit_toon_pop', 'unit_puff_boots', 'meteor_fall', 'meteor_impact', 'cavalry_charge_start', 'bomber_explosion', 'archmage_deploy_voice', 'angel_deploy_voice', 'unit_heal', 'unit_shield', 'unit_heal_v2', 'unit_shield_v2', 'unit_heal_v3', 'unit_heal_v4', 'priest_smite', 'camp_spawn'])
selectors = [arg for arg in unreal.SystemLibrary.get_command_line().split()
             if arg.lower().startswith('-zbattlecue')]
if selectors:
    key, _, cue = selectors[0].partition('=')
    if len(selectors) != 1 or key.lower() != '-zbattlecue' or cue not in names:
        raise ValueError(f'Expected one -ZBattleCue=<name> from {names}, got {selectors}')
    names = [cue]
tools = unreal.AssetToolsHelpers.get_asset_tools()
for name in names:
    file = source / f'{name}.wav'
    with wave.open(str(file)) as wav:
        if (wav.getnchannels(), wav.getsampwidth(), wav.getframerate()) != (1, 2, 24000):
            raise RuntimeError(f'Expected mono PCM16 24 kHz in {file}')
        duration = wav.getnframes() / wav.getframerate()
    task = unreal.AssetImportTask()
    task.set_editor_property('automated', True)
    task.set_editor_property('filename', str(file))
    task.set_editor_property('destination_path', folder)
    task.set_editor_property('replace_existing', True)
    tools.import_asset_tasks([task])
    objects = task.get_objects()
    if len(objects) != 1 or not isinstance(objects[0], unreal.SoundWave):
        raise RuntimeError(f'Failed to import {file}')
    sound = objects[0]
    sound.set_editor_property('looping', name in loops)
    if name in ('unit_card_pop', 'unit_toon_pop', 'unit_puff_boots', 'meteor_fall', 'meteor_impact', 'cavalry_charge_start', 'bomber_explosion', 'archmage_deploy_voice', 'angel_deploy_voice', 'unit_heal', 'unit_shield', 'unit_heal_v2', 'unit_shield_v2', 'unit_heal_v3', 'unit_heal_v4', 'priest_smite', 'camp_spawn'):
        # Keep short placement, launch, and impact transients ready for the first visible frame.
        sound.set_editor_property('loading_behavior', unreal.SoundWaveLoadingBehavior.FORCE_INLINE)
        sound.set_sound_asset_compression_type(unreal.SoundAssetCompressionType.PCM)
    if (sound.get_path_name() != f'{folder}/{name}.{name}' or
            abs(sound.get_editor_property('duration') - duration) > .001 or
            sound.get_editor_property('num_channels') != 1 or
            sound.get_editor_property('looping') != (name in loops) or
            not unreal.EditorAssetLibrary.save_loaded_asset(sound)):
        raise RuntimeError(f'Invalid shared effect {name}')
    unreal.log(f'Battle SFX imported {name} {duration:.3f}s loop={name in loops}')
