"""Build only the unlit material used by the distant sky of map 103."""
from pathlib import Path
import unreal as ue

edit = ue.MaterialEditingLibrary
folder, name = '/Game/B/materials', 'M_SunkenPassSky'
path = folder + '/' + name
if ue.EditorAssetLibrary.does_asset_exist(path):
    mat = ue.load_asset(path)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
edit.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
sky = edit.create_material_expression(mat, ue.MaterialExpressionCustom, -340, 40)
sky.set_editor_property('description', 'Sunken Pass - three drifting cloud bands')
sky.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT3)
sky.set_editor_property('code', Path(__file__).with_name('sunken_pass_sky.hlsl').read_text(encoding='utf-8'))
inputs = {
    'Art': ue.MaterialExpressionTextureObjectParameter,
    'Coords': ue.MaterialExpressionTextureCoordinate,
    'Tint': ue.MaterialExpressionVertexColor,
    'WindU': ue.MaterialExpressionVertexColor,
    'CloudPhase': ue.MaterialExpressionScalarParameter,
}
ports = []
for key in inputs:
    port = ue.CustomInput()
    port.set_editor_property('input_name', key)
    ports.append(port)
sky.set_editor_property('inputs', ports)
for i, (key, cls) in enumerate(inputs.items()):
    node = edit.create_material_expression(mat, cls, -760, i * 175 - 180)
    if key in ('Art', 'CloudPhase'):
        node.set_editor_property('parameter_name', key)
    if key == 'Art':
        node.set_editor_property('texture', ue.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
    if not edit.connect_material_expressions(node, 'A' if key == 'WindU' else '', sky, key):
        raise RuntimeError(key)
if not edit.connect_material_property(sky, '', ue.MaterialProperty.MP_EMISSIVE_COLOR):
    raise RuntimeError(path)
edit.recompile_material(mat)
if not ue.EditorAssetLibrary.save_loaded_asset(mat, False):
    raise RuntimeError(path)
