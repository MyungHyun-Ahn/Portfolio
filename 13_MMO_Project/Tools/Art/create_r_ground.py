"""Build the R-only masked surface from the installed Fab selections. Never replace an asset."""
import unreal as u

ROOT = '/Game/Fab/CombatQWE'
FOLDER = ROOT + '/RGround'
NAME = 'M_R_ScorchedEarth'
assert not u.EditorAssetLibrary.does_asset_exist(FOLDER + '/' + NAME), 'Existing selection is never overwritten'
mat = u.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, u.Material, u.MaterialFactoryNew())
mat.set_editor_property('blend_mode', u.BlendMode.BLEND_MASKED)
mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
lib = u.MaterialEditingLibrary

def node(cls, x, y):
    return lib.create_material_expression(mat, cls, x, y)

burn = node(u.MaterialExpressionCustom, -220, 0)
burn.set_editor_property('description', 'Char bed and staggered ground-fire flipbooks')
burn.set_editor_property('output_type', u.CustomMaterialOutputType.CMOT_FLOAT4)
inputs = []
for name in ['UV', 'Clock', 'Fire', 'Ash']:
    inp = u.CustomInput(); inp.set_editor_property('input_name', name); inputs.append(inp)
burn.set_editor_property('inputs', inputs)
burn.set_editor_property('code', """
float broad = Texture2DSample(Ash, AshSampler, UV*1.83).r;
float fine = Texture2DSample(Ash, AshSampler, UV*7.2).r;
float grit = Texture2DSample(Ash, AshSampler, UV*43.0).r;
float rad = length(UV-.5)*2.;
float edge = .975 - rad + .045*(broad-.5) + .024*(fine-.5);
float2 bed = UV*6.1 + 1.2*float2(broad,Texture2DSample(Ash,AshSampler,UV*2.13+.47).r);
float3 flame = 0.;
// Two offset lattices break the square repeat; both use the authored 8x8 ground burst.
for (int i=0; i<2; ++i) {
 float2 p=i==0 ? bed : float2(dot(bed,float2(.71,.55)),dot(bed,float2(-.55,.71)))+float2(.49,.57);
 float2 id=floor(p); float phase=frac(sin(dot(id,float2(127.1,311.7)))*4375.54);
 float frame=floor(12.+fmod(Clock*(14.+4.*phase)+34.*phase,34.));
 float2 q=(frac(p)-.5)*(1.0+.25*phase)+.5;
 q.x=phase>.5?1.-q.x:q.x;
 float2 atlas=(float2(fmod(frame,8.),floor(frame/8.))+clamp(q,.004,.996))/8.;
 flame=max(flame,Texture2DSampleLevel(Fire,FireSampler,atlas,1).rgb);
}
float coal=.014+.055*broad+.050*fine+.055*grit;
float embers=pow(saturate(1.-abs(fine-.43)*9.),4.)*(.035+.14*grit);
float heat=saturate(pow(flame.r,.76)*(.58+.53*fine));
float3 rgb=coal*float3(.88,.72,.74)+embers*float3(.95,.029,.01)+heat*float3(.88,.012,.006)+pow(heat,3.)*float3(.7,.11,.018);
return float4(rgb, saturate(edge*45.));
""")
for name, expr in [('UV',node(u.MaterialExpressionTextureCoordinate,-650,-300)), ('Clock',node(u.MaterialExpressionTime,-650,-150))]:
    assert lib.connect_material_expressions(expr,'',burn,name)
for y,name,path in [(0,'Fire','/RS/Textures/T_FireBurstGround05'),(200,'Ash','/WhirlwindDeps/Textures/T_SD_Noise004V2')]:
    tex=node(u.MaterialExpressionTextureObject,-650,y); tex.texture=u.load_asset(ROOT+path); assert tex.texture
    assert lib.connect_material_expressions(tex,'',burn,name)
assert lib.connect_material_property(burn,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
mask=node(u.MaterialExpressionComponentMask,0,180)
mask.set_editor_property('r',False); mask.set_editor_property('g',False); mask.set_editor_property('a',True)
assert lib.connect_material_expressions(burn,'',mask,'')
assert lib.connect_material_property(mask,'',u.MaterialProperty.MP_OPACITY_MASK)
lib.recompile_material(mat)
assert u.EditorAssetLibrary.save_loaded_asset(mat)
