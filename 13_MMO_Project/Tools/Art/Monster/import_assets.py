"""UnrealEditor-Cmd 프로젝트 -run=pythonscript -script=이파일 -EnablePlugins=PythonScriptPlugin -unattended -nop4"""
from pathlib import Path

import unreal as ue


DESTINATION = '/Game/VFX/Monster'
SOURCE = Path(__file__).resolve().parent


def build_material():
    # 플레이어의 W·E와 별개로 몬스터 메시의 UV0 두 성분을 각각 스칼라로 읽는다.
    name = 'M_MonsterAttack'
    path = f'{DESTINATION}/{name}'
    assets = ue.EditorAssetLibrary
    graph = ue.MaterialEditingLibrary
    if assets.does_asset_exist(path):
        material = assets.load_asset(path)
        assert isinstance(material, ue.Material)
        graph.delete_all_material_expressions(material)
    else:
        tools = ue.AssetToolsHelpers.get_asset_tools()
        material = tools.create_asset(name, DESTINATION, ue.Material, ue.MaterialFactoryNew())
    material.set_editor_property('two_sided', True)
    material.set_editor_property('blend_mode', ue.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property('shading_model', ue.MaterialShadingModel.MSM_UNLIT)

    def node(kind, x, y):
        return graph.create_material_expression(material, kind, x, y)

    def link(source, target, pin=''):
        if not graph.connect_material_expressions(source, '', target, pin):
            raise RuntimeError(f'{source.get_name()} -> {target.get_name()}.{pin}')

    uv = node(ue.MaterialExpressionTextureCoordinate, -1100, 480)

    def channel(component, y):
        mask = node(ue.MaterialExpressionComponentMask, -880, y)
        # 기본값이 RG라서 사용할 채널만 켜면 나머지 하나가 그대로 남는다.
        for key in 'rgba':
            mask.set_editor_property(key, key == component)
        link(uv, mask)
        return mask

    phase = node(ue.MaterialExpressionScalarParameter, -880, 180)
    phase.set_editor_property('parameter_name', 'Phase')
    phase.set_editor_property('default_value', .5)
    start = channel('r', 390)
    duration = channel('g', 610)
    elapsed = node(ue.MaterialExpressionSubtract, -670, 260)
    link(phase, elapsed, 'A')
    link(start, elapsed, 'B')
    remaining = node(ue.MaterialExpressionSubtract, -490, 540)
    link(duration, remaining, 'A')
    link(elapsed, remaining, 'B')

    # 시작과 끝 중 더 가까운 경계에서만 짧게 페이드한다.
    distance = node(ue.MaterialExpressionMin, -310, 320)
    link(elapsed, distance, 'A')
    link(remaining, distance, 'B')
    edge = node(ue.MaterialExpressionMultiply, -130, 320)
    edge.set_editor_property('const_b', 85.)
    link(distance, edge, 'A')
    opacity = node(ue.MaterialExpressionSaturate, 40, 320)
    link(edge, opacity)
    color = node(ue.MaterialExpressionVertexColor, -380, -120)
    emission = node(ue.MaterialExpressionMultiply, -130, -120)
    emission.set_editor_property('const_b', 2.6)
    link(color, emission, 'A')
    for source, prop in ((emission, ue.MaterialProperty.MP_EMISSIVE_COLOR), (opacity, ue.MaterialProperty.MP_OPACITY)):
        if not graph.connect_material_property(source, '', prop):
            raise RuntimeError(str(prop))
    graph.recompile_material(material)
    return material


def import_mesh(name, material):
    task = ue.AssetImportTask()
    task.filename = str(SOURCE / (name + '.fbx'))
    task.destination_path = DESTINATION
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.replace_existing_settings = True
    options = ue.FbxImportUI()
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = ue.FBXImportType.FBXIT_STATIC_MESH
    options.import_as_skeletal = False
    options.import_materials = False
    options.import_textures = False
    settings = options.static_mesh_import_data
    settings.auto_generate_collision = False
    settings.generate_lightmap_u_vs = False
    settings.combine_meshes = True
    settings.vertex_color_import_option = ue.VertexColorImportOption.REPLACE
    settings.convert_scene = True
    settings.convert_scene_unit = True
    settings.force_front_x_axis = False
    task.options = options
    ue.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh, = [obj for obj in task.get_objects() if isinstance(obj, ue.StaticMesh)]
    assert mesh.get_path_name() == f'{DESTINATION}/{name}.{name}'
    assert len(mesh.static_materials) == 1
    mesh.set_material(0, material)
    bounds_cm = mesh.get_bounding_box()
    print(name, bounds_cm.min, bounds_cm.max)
    assert bounds_cm.min.x > 0 and bounds_cm.min.z > 0
    if name == 'SM_Bite':
        assert abs((bounds_cm.max.x + bounds_cm.min.x) / 2 - 90) < 1
    else:
        assert abs(bounds_cm.max.x - 200) < 1
    return mesh


# W와 같은 임포터로 정점 색과 UV를 보존하되 플레이어 재질은 건드리지 않는다.
ue.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
material = build_material()
meshes = [import_mesh(name, material) for name in ('SM_Bite', 'SM_Claw')]
for asset in [material, *meshes]:
    if not ue.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError(asset.get_path_name())
print('MONSTER_FX_IMPORT_OK')
