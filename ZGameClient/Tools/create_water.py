"""Build only /Game/B/materials/M_Water with the UE Python commandlet."""
from pathlib import Path
import unreal as ue

edit = ue.MaterialEditingLibrary
folder, name = '/Game/B/materials', 'M_Water'
path = folder + '/' + name
if ue.EditorAssetLibrary.does_asset_exist(path):
    mat = ue.load_asset(path)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())

edit.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
wave = edit.create_material_expression(mat, ue.MaterialExpressionCustom, -340, 40)
wave.set_editor_property('description', 'Courtyard water and shore wash')
wave.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT3)
wave.set_editor_property('code', Path(__file__).with_name('water.hlsl').read_text(encoding='utf-8'))

inputs = {
    'Art': ue.MaterialExpressionTextureObjectParameter,
    'Stone': ue.MaterialExpressionTextureObjectParameter,
    'Coords': ue.MaterialExpressionTextureCoordinate,
    'Shore': ue.MaterialExpressionVertexColor,
    'IsBank': ue.MaterialExpressionVertexColor,
    'WaterPhase': ue.MaterialExpressionScalarParameter,
}
ports = []
for key in inputs:
    port = ue.CustomInput()
    port.set_editor_property('input_name', key)
    ports.append(port)
wave.set_editor_property('inputs', ports)
for i, (key, cls) in enumerate(inputs.items()):
    node = edit.create_material_expression(mat, cls, -770, i * 170 - 180)
    if key in ('Art', 'Stone', 'WaterPhase'):
        node.set_editor_property('parameter_name', key)
    if key in ('Art', 'Stone'):
        node.set_editor_property('texture', ue.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
    if not edit.connect_material_expressions(node, 'A' if key == 'IsBank' else '', wave, key):
        raise RuntimeError(key)
if not edit.connect_material_property(wave, '', ue.MaterialProperty.MP_EMISSIVE_COLOR):
    raise RuntimeError(path)
edit.recompile_material(mat)
if not ue.EditorAssetLibrary.save_loaded_asset(mat, False):
    raise RuntimeError(path)
