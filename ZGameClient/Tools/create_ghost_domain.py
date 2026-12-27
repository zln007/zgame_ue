"""Build just /Game/B/materials/M_GhostDomainFX using the UE Python commandlet."""
from pathlib import Path
import unreal as ue

edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
folder, name = '/Game/B/materials', 'M_GhostDomainFX'
path = folder + '/' + name
if assets.does_asset_exist(path):
    mat = assets.load_asset(path)
    edit.delete_all_material_expressions(mat)
else:
    mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(
        name, folder, ue.Material, ue.MaterialFactoryNew())
mat.set_editor_property('two_sided', True)
mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)


def node(cls, x, y):
    return edit.create_material_expression(mat, cls, x, y)


def wire(src, dst, pin, out_pin=''):
    if not edit.connect_material_expressions(src, out_pin, dst, pin):
        raise RuntimeError(f'{dst} {pin}')


def output(src, prop):
    if not edit.connect_material_property(src, '', prop):
        raise RuntimeError(str(prop))


coords = node(ue.MaterialExpressionTextureCoordinate, -1080, -120)
state = node(ue.MaterialExpressionVertexColor, -1080, 100)
clock = node(ue.MaterialExpressionScalarParameter, -1080, 320)
clock.set_editor_property('parameter_name', 'DomainClock')
clock.set_editor_property('default_value', 0.0)
mobile = node(ue.MaterialExpressionScalarParameter, -1080, 500)
mobile.set_editor_property('parameter_name', 'MobileFlag')
mobile.set_editor_property('default_value', 0.0)
color_mode = node(ue.MaterialExpressionScalarParameter, -1080, 680)
color_mode.set_editor_property('parameter_name', 'ColorMode')
color_mode.set_editor_property('default_value', 1.0)

color = node(ue.MaterialExpressionCustom, -680, 40)
color.set_editor_property('description', 'Circular obsidian red-black ghost domain with rotating rune ring and flowing qi')
color.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT4)
color.set_editor_property('code', Path(__file__).with_name('ghost_domain_color.hlsl').read_text(encoding='utf8'))
ports = []
for key in ('Coords', 'State', 'DomainClock', 'MobileFlag', 'ColorMode'):
    port = ue.CustomInput()
    port.set_editor_property('input_name', key)
    ports.append(port)
color.set_editor_property('inputs', ports)
wire(coords, color, 'Coords')
wire(state, color, 'State')
wire(clock, color, 'DomainClock')
wire(mobile, color, 'MobileFlag')
wire(color_mode, color, 'ColorMode')

rgb = node(ue.MaterialExpressionComponentMask, -320, -100)
for ch, val in (('r', True), ('g', True), ('b', True), ('a', False)):
    rgb.set_editor_property(ch, val)
wire(color, rgb, '')
output(rgb, ue.MaterialProperty.MP_EMISSIVE_COLOR)

alpha = node(ue.MaterialExpressionComponentMask, -320, 120)
for ch, val in (('r', False), ('g', False), ('b', False), ('a', True)):
    alpha.set_editor_property(ch, val)
wire(color, alpha, '')
output(alpha, ue.MaterialProperty.MP_OPACITY)

edit.recompile_material(mat)
if not assets.save_loaded_asset(mat, False):
    raise RuntimeError(path)
print('M_GhostDomainFX saved:', path)
