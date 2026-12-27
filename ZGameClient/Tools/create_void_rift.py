"""Build /Game/B/materials/M_VoidRift using the UE Python commandlet."""
from pathlib import Path
import unreal as ue

edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
folder, name = '/Game/B/materials', 'M_VoidRift'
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


def wire(src, dst, pin, out_pin=''):
    if not edit.connect_material_expressions(src, out_pin, dst, pin):
        raise RuntimeError(f'{dst} {pin}')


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
    for key in ('Coords', 'State', 'FlowDir'):
        port = ue.CustomInput()
        port.set_editor_property('input_name', key)
        ports.append(port)
    expr.set_editor_property('inputs', ports)
    wire(coords, expr, 'Coords')
    wire(state, expr, 'State')
    wire(state, expr, 'FlowDir', 'A')
    return expr


color = shader('void_rift.hlsl', 'Cosmic void rift tear, nebula vortex, cyan lightning and smoke',
               ue.CustomMaterialOutputType.CMOT_FLOAT4, -135)
offset = shader('void_rift_lens.hlsl', 'Subtle radial void refraction',
                ue.CustomMaterialOutputType.CMOT_FLOAT2, 320)

for i, prop in enumerate((ue.MaterialProperty.MP_EMISSIVE_COLOR, ue.MaterialProperty.MP_OPACITY)):
    mask = node(ue.MaterialExpressionComponentMask, -325, i * 180 - 120)
    for ch in 'rgba':
        mask.set_editor_property(ch, (ch == 'a') == bool(i))
    wire(color, mask, '')
    output(mask, prop)
output(offset, ue.MaterialProperty.MP_REFRACTION)

edit.recompile_material(mat)
if not assets.save_loaded_asset(mat, False):
    raise RuntimeError(path)
print('M_VoidRift saved:', path)
