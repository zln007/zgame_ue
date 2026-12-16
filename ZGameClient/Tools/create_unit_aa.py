"""UE commandlet. Build only the battlefield troop materials, preserving shared art."""
from pathlib import Path
import unreal as ue

edit = ue.MaterialEditingLibrary
assets = ue.EditorAssetLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
folder = '/Game/B/materials'

def get(name, cls, factory):
    path = folder + '/' + name
    obj = ue.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, folder, cls, factory)
    if not isinstance(obj, cls):
        raise RuntimeError(path)
    return obj

def save(obj):
    if not assets.save_loaded_asset(obj, False):
        raise RuntimeError(obj.get_path_name())
    ue.log('Unit AA saved ' + obj.get_path_name())

# Inherit lighting and shadow settings from the two existing masked materials.
for parent in ('M_Painted', 'M_Mobile'):
    core = get(parent + 'Unit', ue.MaterialInstanceConstant, ue.MaterialInstanceConstantFactoryNew())
    edit.set_material_instance_parent(core, ue.load_asset(folder + '/' + parent))
    overrides = core.get_editor_property('base_property_overrides')
    overrides.set_editor_property('override_opacity_mask_clip_value', True)
    overrides.set_editor_property('opacity_mask_clip_value', 0.95)
    core.set_editor_property('base_property_overrides', overrides)
    edit.update_material_instance(core)
    save(core)

mat = get('M_UnitEdge', ue.Material, ue.MaterialFactoryNew())
edit.delete_all_material_expressions(mat)
mat.set_editor_property('two_sided', True)
mat.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)

def node(cls, x, y):
    return edit.create_material_expression(mat, cls, x, y)

shader = node(ue.MaterialExpressionCustom, -470, 0)
shader.set_editor_property('description', 'Battle unit edge coverage')
shader.set_editor_property('output_type', ue.CustomMaterialOutputType.CMOT_FLOAT4)
shader.set_editor_property('code', Path(__file__).with_name('unit_edge.hlsl').read_text(encoding='utf8'))
sources = [('Art',ue.MaterialExpressionTextureObjectParameter), ('Coords',ue.MaterialExpressionTextureCoordinate),
           ('AtlasStep',ue.MaterialExpressionVectorParameter), ('Tint',ue.MaterialExpressionVertexColor)]
ports = []
for key, cls in sources:
    pin = ue.CustomInput()
    pin.set_editor_property('input_name',key)
    ports.append(pin)
shader.set_editor_property('inputs', ports)
for i,(key,cls) in enumerate(sources):
    src = node(cls,-880,200*i-250)
    if key in ('Art','AtlasStep'):
        src.set_editor_property('parameter_name',key)
    if key == 'Art':
        src.set_editor_property('texture',ue.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
    if key == 'AtlasStep':
        src.set_editor_property('default_value',ue.LinearColor(1/2048,1/2048,0,0))
    if not edit.connect_material_expressions(src,'',shader,key):
        raise RuntimeError(key)
for i,prop in enumerate((ue.MaterialProperty.MP_EMISSIVE_COLOR,ue.MaterialProperty.MP_OPACITY)):
    split = node(ue.MaterialExpressionComponentMask,-210,i*180)
    for channel in 'rgba':
        split.set_editor_property(channel,(channel=='a')==bool(i))
    if not edit.connect_material_expressions(shader,'',split,'') or not edit.connect_material_property(split,'',prop):
        raise RuntimeError(str(prop))
edit.recompile_material(mat)
save(mat)
