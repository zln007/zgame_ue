"""Build the narrow refraction pass for the laser. Run as a UE Python commandlet."""
from pathlib import Path
import unreal as ue

assets = ue.EditorAssetLibrary
edit = ue.MaterialEditingLibrary
folder, name = '/Game/B/materials', 'M_LaserWake'
path = folder + '/' + name
mat = ue.load_asset(path) if assets.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(
    name, folder, ue.Material, ue.MaterialFactoryNew())
edit.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property('refraction_method', ue.RefractionMode.RM_2D_OFFSET)


def node(kind, x, y):
    return edit.create_material_expression(mat, kind, x, y)


warp = node(ue.MaterialExpressionCustom, -475, 100)
warp.set_editor_property('description', 'Laser edge refraction')
warp.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT2)
warp.set_editor_property('code', Path(__file__).with_name('laser_wake.hlsl').read_text())
inputs = []
for key in ('Coords', 'State'):
    port = ue.CustomInput()
    port.set_editor_property('input_name', key)
    inputs.append(port)
warp.set_editor_property('inputs', inputs)
for key, source in [('Coords', node(ue.MaterialExpressionTextureCoordinate, -850, 0)),
                    ('State', node(ue.MaterialExpressionVertexColor, -850, 220))]:
    if not edit.connect_material_expressions(source, '', warp, key):
        raise RuntimeError(key)

# This material only offsets the opaque scene. Beam colour comes from the two existing FX layers.
clear = node(ue.MaterialExpressionConstant, -300, -140)
clear.set_editor_property('r', 0.0)
for expr, prop in [(clear, ue.MaterialProperty.MP_OPACITY), (warp, ue.MaterialProperty.MP_REFRACTION)]:
    if not edit.connect_material_property(expr, '', prop):
        raise RuntimeError(str(prop))
edit.recompile_material(mat)
if not assets.save_loaded_asset(mat, False):
    raise RuntimeError(path)
