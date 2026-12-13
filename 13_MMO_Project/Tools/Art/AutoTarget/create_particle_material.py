"""UnrealEditor-Cmd project -run=pythonscript -script=<absolute script> -unattended -nop4

M_AutoTargetFlux와 같은 모양의 Niagara 메시 파티클용 재질을 만든다.
Phase를 컴포넌트 파라미터 대신 Niagara Dynamic Parameter 0번(Param1)에서 읽는다.
이미터가 파티클 나이 0..1을 거기에 싣으므로 이미터 수명이 곧 표시 시간이다(MMOSkillFxAssets 커맨드릿).
경량(Stateless) 이미터는 Particle Relative Time을 재질에 넘기지 않아 이 방식을 쓴다.
"""
import unreal as ue

ROOT = '/Game/VFX/AutoTarget'
NAME = 'M_AutoTargetFlux_Particle'
A = ue.EditorAssetLibrary
L = ue.MaterialEditingLibrary
path = ROOT + '/' + NAME
m = A.load_asset(path) if A.does_asset_exist(path) else ue.AssetToolsHelpers.get_asset_tools().create_asset(NAME, ROOT, ue.Material, ue.MaterialFactoryNew())
L.delete_all_material_expressions(m)
m.set_editor_property('two_sided', True)
m.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
m.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)
# 쿠킹된 게임은 사용처 플래그를 스스로 켜지 못한다.
m.set_editor_property('used_with_niagara_mesh_particles', True)


def node(cls, x, y):
    return L.create_material_expression(m, cls, x, y)


def link(src, dst, pin):
    assert L.connect_material_expressions(src, '', dst, pin), pin


phase = node(ue.MaterialExpressionDynamicParameter, -600, 120)
uv = node(ue.MaterialExpressionTextureCoordinate, -600, 280)
# 메시 파티클에서 Vertex Color는 메시의 정점 색이다(파티클 색은 Particle Color).
vert = node(ue.MaterialExpressionVertexColor, -600, -100)
# 이하 M_AutoTargetFlux와 같다. UV.x를 따라 전면이 열리고 마지막에는 잔광이 사라진다.
axis = node(ue.MaterialExpressionComponentMask, -500, 280)
axis.set_editor_property('r', True)
link(uv, axis, '')
width = node(ue.MaterialExpressionComponentMask, -500, 450)
width.set_editor_property('g', True)
link(uv, width, '')
delta = node(ue.MaterialExpressionSubtract, -280, 150)
link(phase, delta, 'A')
link(axis, delta, 'B')
remain = node(ue.MaterialExpressionSubtract, -70, 350)
link(width, remain, 'A')
link(delta, remain, 'B')
minimum = node(ue.MaterialExpressionMin, 120, 210)
link(delta, minimum, 'A')
link(remain, minimum, 'B')
edge = node(ue.MaterialExpressionMultiply, 320, 210)
edge.set_editor_property('const_b', 85.)
link(minimum, edge, 'A')
opacity = node(ue.MaterialExpressionSaturate, 490, 210)
link(edge, opacity, '')
glow = node(ue.MaterialExpressionMultiply, -280, -110)
glow.set_editor_property('const_b', 2.6)
link(vert, glow, 'A')
assert L.connect_material_property(glow, '', ue.MaterialProperty.MP_EMISSIVE_COLOR)
assert L.connect_material_property(opacity, '', ue.MaterialProperty.MP_OPACITY)
L.recompile_material(m)
assert A.save_loaded_asset(m, False)
print('AUTOTARGET_PARTICLE_MATERIAL_OK')
