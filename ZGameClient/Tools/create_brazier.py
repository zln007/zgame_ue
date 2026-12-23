"""Build just /Game/B/materials/M_Brazier using the UE Python commandlet."""
from pathlib import Path
import unreal as ue

edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
folder, name = '/Game/B/materials', 'M_Brazier'
path = folder + '/' + name
mat = ue.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
    name, folder, ue.Material, ue.MaterialFactoryNew())
edit.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_MASKED)
mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)

fire = edit.create_material_expression(mat, ue.MaterialExpressionCustom, -380, 40)
fire.set_editor_property('description', 'Courtyard animated cartoon brazier fire')
fire.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT4)
fire.set_editor_property('code', Path(__file__).with_name('brazier.hlsl').read_text(encoding='utf-8'))

inputs = {
    'Art': ue.MaterialExpressionTextureObjectParameter,
    'Front': ue.MaterialExpressionTextureObjectParameter,
    'Coords': ue.MaterialExpressionTextureCoordinate,
    'PhaseSeed': ue.MaterialExpressionVertexColor,
    'FlamePhase': ue.MaterialExpressionScalarParameter,
}
ports = []
for key in inputs:
    port = ue.CustomInput()
    port.set_editor_property('input_name', key)
    ports.append(port)
fire.set_editor_property('inputs', ports)

white = ue.load_asset('/Engine/EngineResources/WhiteSquareTexture')
for i, (key, cls) in enumerate(inputs.items()):
    node = edit.create_material_expression(mat, cls, -800, i * 175 - 200)
    if key in ('Art', 'Front', 'FlamePhase'):
        node.set_editor_property('parameter_name', key)
    if key in ('Art', 'Front'):
        node.set_editor_property('texture', white)
    if not edit.connect_material_expressions(node, 'A' if key == 'PhaseSeed' else '', fire, key):
        raise RuntimeError(key)

rgb = edit.create_material_expression(mat, ue.MaterialExpressionComponentMask, -80, -60)
for ch, val in (('r', True), ('g', True), ('b', True), ('a', False)):
    rgb.set_editor_property(ch, val)
if not edit.connect_material_expressions(fire, '', rgb, ''):
    raise RuntimeError('rgb')
if not edit.connect_material_property(rgb, '', ue.MaterialProperty.MP_EMISSIVE_COLOR):
    raise RuntimeError('MP_EMISSIVE_COLOR')

alpha = edit.create_material_expression(mat, ue.MaterialExpressionComponentMask, -80, 140)
for ch, val in (('r', False), ('g', False), ('b', False), ('a', True)):
    alpha.set_editor_property(ch, val)
if not edit.connect_material_expressions(fire, '', alpha, ''):
    raise RuntimeError('alpha')
if not edit.connect_material_property(alpha, '', ue.MaterialProperty.MP_OPACITY_MASK):
    raise RuntimeError('MP_OPACITY_MASK')

edit.recompile_material(mat)
if not assets.save_loaded_asset(mat, False):
    raise RuntimeError(path)
print('M_Brazier saved:', path)
