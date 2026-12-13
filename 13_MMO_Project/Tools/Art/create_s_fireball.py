"""Build the S sphere material using the installed Fab noise; do not overwrite selections."""
import unreal as u

folder = '/Game/Fab/CombatQWE/SFireball'
name = 'M_S_Fireball'
assets = u.EditorAssetLibrary
assert not assets.does_asset_exist(folder + '/' + name)
noise = u.load_asset('/Game/Fab/CombatQWE/WhirlwindDeps/Textures/T_SD_Noise004V2')
assert noise
mat = u.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, u.Material, u.MaterialFactoryNew())
mat.set_editor_property('shading_model', u.MaterialShadingModel.MSM_UNLIT)
lib = u.MaterialEditingLibrary
shader = lib.create_material_expression(mat, u.MaterialExpressionCustom, 0, 0)
shader.set_editor_property('description', 'Rolling flame cells inside a saturated limb')
inputs = []
pins = [('UV', u.MaterialExpressionTextureCoordinate), ('Clock', u.MaterialExpressionTime),
                                ('Normal', u.MaterialExpressionPixelNormalWS), ('View', u.MaterialExpressionCameraVectorWS),
                                ('Noise', u.MaterialExpressionTextureObject)]
for pin, cls in pins:
    inp = u.CustomInput()
    inp.set_editor_property('input_name', pin)
    inputs.append(inp)
shader.set_editor_property('inputs', inputs)
for y, (pin, cls) in enumerate(pins):
    node = lib.create_material_expression(mat, cls, -500, 150*y)
    if pin == 'Noise':
        node.texture = noise
    assert lib.connect_material_expressions(node, '', shader, pin)
shader.set_editor_property('code', '''
float2 flow = UV*float2(4.,2.) + Clock*float2(.42,-.24);
float curl = Texture2DSample(Noise,NoiseSampler,flow*.66).r;
float cell = Texture2DSample(Noise,NoiseSampler,flow+curl*.48).r;
float heat = saturate(dot(normalize(Normal),normalize(View))) + .22*(cell-.5);
float3 shell = lerp(float3(.40,.004,.001),float3(1.35,.085,.002),smoothstep(.23,.64,heat));
return lerp(shell,float3(2.8,1.64,.048),smoothstep(.66,.83,heat));
''')
assert lib.connect_material_property(shader, '', u.MaterialProperty.MP_EMISSIVE_COLOR)
lib.recompile_material(mat)
assert assets.save_loaded_asset(mat)
