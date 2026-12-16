"""UE editor commandlet. Build the small set of shared board shaders under B."""
import unreal as ue

edit = ue.MaterialEditingLibrary
tools = ue.AssetToolsHelpers.get_asset_tools()
P = ue.MaterialProperty
folder = '/Game/B/materials'
white = ue.load_asset('/Engine/EngineResources/WhiteSquareTexture')

def make(name, textured=False, blend=ue.BlendMode.BLEND_OPAQUE, lit=False):
    path = folder + '/' + name
    mat = ue.load_asset(path) if ue.EditorAssetLibrary.does_asset_exist(path) else tools.create_asset(name, folder, ue.Material, ue.MaterialFactoryNew())
    edit.delete_all_material_expressions(mat)
    mat.set_editor_property('two_sided', True)
    mat.set_editor_property('blend_mode', blend)
    mat.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_DEFAULT_LIT if lit else ue.MaterialShadingModel.MSM_UNLIT)
    def node(cls, x, y):
        return edit.create_material_expression(mat,cls,x,y)
    def link(src, target, port, output=''):
        if not edit.connect_material_expressions(src,output,target,port):
            raise RuntimeError(name + ' ' + port)
    def result(src, slot, output=''):
        if not edit.connect_material_property(src,output,slot):
            raise RuntimeError(name + ' ' + str(slot))
    color = node(ue.MaterialExpressionVertexColor,-950,0)
    rgb = color
    if textured:
        tex = node(ue.MaterialExpressionTextureSampleParameter2D,-950,250)
        tex.set_editor_property('parameter_name','Art')
        tex.set_editor_property('texture',white)
        rgb = node(ue.MaterialExpressionMultiply,-650,0)
        link(tex,rgb,'A')
        link(color,rgb,'B')
        if blend == ue.BlendMode.BLEND_MASKED:
            result(tex,P.MP_OPACITY_MASK,'A')
    if name in ('M_Rim', 'M_Sparks'):
        # Bright pass uses the sampled silhouette only. The front opaque sprite masks the interior.
        rgb = node(ue.MaterialExpressionMultiply,-310,0)
        link(color,rgb,'A')
        rgb.set_editor_property('const_b',1.5 if name=='M_Rim' else 2.1)
    if lit:
        result(rgb,P.MP_BASE_COLOR)
        em = node(ue.MaterialExpressionMultiply,-320,100)
        link(rgb,em,'A')
        em.set_editor_property('const_b',0.67)
        result(em,P.MP_EMISSIVE_COLOR)
        one = node(ue.MaterialExpressionConstant,-300,300)
        one.set_editor_property('r',1.0)
        result(one,P.MP_ROUGHNESS)
    else:
        result(rgb,P.MP_EMISSIVE_COLOR)
    if blend in [ue.BlendMode.BLEND_TRANSLUCENT,ue.BlendMode.BLEND_ADDITIVE]:
        if textured:
            opacity=node(ue.MaterialExpressionMultiply,-400,400)
            link(tex,opacity,'A','A')
            link(color,opacity,'B','A')
            result(opacity,P.MP_OPACITY)
        else:
            result(color,P.MP_OPACITY,'A')
    edit.recompile_material(mat)
    if not ue.EditorAssetLibrary.save_loaded_asset(mat,False):
        raise RuntimeError(path)

make('M_Painted',True,ue.BlendMode.BLEND_MASKED,True)
make('M_Mobile',True,ue.BlendMode.BLEND_MASKED)
make('M_Sky')
make('M_Haze',False,ue.BlendMode.BLEND_TRANSLUCENT)
make('M_Echo',True,ue.BlendMode.BLEND_TRANSLUCENT)
make('M_Sparks',False,ue.BlendMode.BLEND_ADDITIVE)
make('M_Rim',True,ue.BlendMode.BLEND_ADDITIVE)
