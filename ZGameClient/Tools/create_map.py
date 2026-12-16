import unreal

path = '/Game/A/Scene/Startup'
if not unreal.EditorAssetLibrary.does_asset_exist(path):
    world = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        'Startup', '/Game/A/Scene', unreal.World, unreal.WorldFactory())
    if not world or not unreal.EditorAssetLibrary.save_loaded_asset(world, False):
        raise RuntimeError('Failed to save Startup map')
