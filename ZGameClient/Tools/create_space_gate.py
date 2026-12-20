"""Rebuild just /Game/B/materials/M_SpaceGate using the UE Python commandlet."""
from pathlib import Path
import unreal as ue

edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
folder, name = '/Game/B/materials', 'M_SpaceGate'
path = folder + '/' + name
mat = ue.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
    name, folder, ue.Material, ue.MaterialFactoryNew())
edit.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property('refraction_method', ue.RefractionMode.RM_2D_OFFSET)


def node(cls, x, y):
    return edit.create_material_expression(mat, cls, x, y)


def wire(src, dst, pin):
    if not edit.connect_material_expressions(src, '', dst, pin):
        raise RuntimeError(str(dst) + ' ' + pin)


def output(src, prop):
    if not edit.connect_material_property(src, '', prop):
        raise RuntimeError(str(prop))


coords = node(ue.MaterialExpressionTextureCoordinate, -1040, 0)
state = node(ue.MaterialExpressionVertexColor, -1040, 220)


def shader(file, description, kind, y):
    expr = node(ue.MaterialExpressionCustom, -685, y)
    expr.set_editor_property('description', description)
    expr.set_editor_property('output_type', kind)
    expr.set_editor_property('code', Path(__file__).with_name(file).read_text(encoding='utf8'))
    ports = []
    for key in ('Coords', 'State'):
        port = ue.CustomInput()
        port.set_editor_property('input_name', key)
        ports.append(port)
    expr.set_editor_property('inputs', ports)
    wire(coords, expr, 'Coords')
    wire(state, expr, 'State')
    return expr


# Separate the distortion pass so it never pays for the disk and volumetric wisps.
color = shader('space_gate.hlsl', 'Horizon, disk and exit mist', ue.CustomMaterialOutputType.CMOT_FLOAT4, -135)
offset = shader('space_lens.hlsl', 'Radial distortion', ue.CustomMaterialOutputType.CMOT_FLOAT2, 320)
for i, prop in enumerate((ue.MaterialProperty.MP_EMISSIVE_COLOR, ue.MaterialProperty.MP_OPACITY)):
    mask = node(ue.MaterialExpressionComponentMask, -325, i * 180 - 120)
    for channel in 'rgba':
        mask.set_editor_property(channel, (channel == 'a') == bool(i))
    wire(color, mask, '')
    output(mask, prop)
output(offset, ue.MaterialProperty.MP_REFRACTION)
edit.recompile_material(mat)
if not assets.save_loaded_asset(mat, False):
    raise RuntimeError(path)
