"""UE editor commandlet to compile the continuous battlefield surface."""
from pathlib import Path
import unreal as ue
e = ue.MaterialEditingLibrary
folder = '/Game/B/materials'
def make(name, mobile):
    path = folder + '/' + name
    m = ue.load_asset(path) if ue.EditorAssetLibrary.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    e.delete_all_material_expressions(m)
    m.set_editor_property('two_sided',True)
    m.set_editor_property('shading_model',ue.MaterialShadingModel.MSM_UNLIT if mobile else ue.MaterialShadingModel.MSM_DEFAULT_LIT)
    def node(cls,x,y):
        return e.create_material_expression(m,cls,x,y)
    s = node(ue.MaterialExpressionCustom,-410,0)
    s.set_editor_property('description','Contiguous battlefield terrain')
    s.set_editor_property('output_type',ue.CustomMaterialOutputType.CMOT_FLOAT3)
    s.set_editor_property('code',Path(__file__).with_name('shore.hlsl').read_text())
    ports=[]
    maps=['Art','FrostMap','CoalMap','MireMap','Distances']
    inputs=maps+['UV','Tint','WorldSize','BoardPosition']
    for n in inputs:
        v=ue.CustomInput()
        v.set_editor_property('input_name',n)
        ports.append(v)
    s.set_editor_property('inputs',ports)
    for j,n in enumerate(inputs):
        if n in maps:
            tex=node(ue.MaterialExpressionTextureObjectParameter,-800,j*180)
            tex.set_editor_property('texture',ue.load_asset('/Engine/EngineResources/WhiteSquareTexture'))
            tex.set_editor_property('parameter_name',n)
        elif n=='BoardPosition':
            tex=node(ue.MaterialExpressionLocalPosition,-800,j*180)
        elif n=='WorldSize':
            tex=node(ue.MaterialExpressionScalarParameter,-800,j*180)
            tex.set_editor_property('parameter_name',n)
        else:
            tex=node(ue.MaterialExpressionTextureCoordinate if n=='UV' else ue.MaterialExpressionVertexColor,-800,j*180)
        assert e.connect_material_expressions(tex,'',s,n),n
    p=ue.MaterialProperty
    if mobile:
        assert e.connect_material_property(s,'',p.MP_EMISSIVE_COLOR)
    else:
        assert e.connect_material_property(s,'',p.MP_BASE_COLOR)
        em=node(ue.MaterialExpressionMultiply,-200,100)
        assert e.connect_material_expressions(s,'',em,'A')
        em.set_editor_property('const_b',.67)
        assert e.connect_material_property(em,'',p.MP_EMISSIVE_COLOR)
        rough=node(ue.MaterialExpressionConstant,-200,330)
        rough.set_editor_property('r',1.)
        assert e.connect_material_property(rough,'',p.MP_ROUGHNESS)
    e.recompile_material(m)
    assert ue.EditorAssetLibrary.save_loaded_asset(m,False)

make('M_SoftTerrain', False)
make('M_SoftTerrainMobile', True)
