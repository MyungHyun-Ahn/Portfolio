"""UnrealEditor-Cmd: -run=pythonscript -script=<이 파일> -AllowCommandletRendering -d3d12"""

import unreal


FOLDER = "/Game/Art/Outline"
NAME = "M_MonsterHoverOutline"
EDITOR = unreal.MaterialEditingLibrary

# 스텐실은 포인트 샘플링한다. 뷰포트 밖의 이웃은 같은 뷰의 끝 픽셀로 제한한다.
OUTLINE_CODE = """
if (Center.r == 1.0)
    return Scene.rgb;

float2 uv = GetDefaultSceneTextureUV(Parameters, PPI_CustomStencil);
float2 texel = GetSceneTextureBufferSize(PPI_CustomStencil).zw;
const float2 offsets[4] = {float2(-1, 0), float2(1, 0), float2(0, -1), float2(0, 1)};
[unroll]
for (int i = 0; i < 4; ++i)
{
    float2 neighbor = ClampSceneTextureUV(uv + offsets[i] * texel, PPI_CustomStencil);
    if (SceneTextureLookup(neighbor, PPI_CustomStencil, false).r == 1.0)
        return float3(1.0, 0.55, 0.08);
}
return Scene.rgb;
"""


def generate():
    path = f"{FOLDER}/{NAME}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.EditorAssetLibrary.load_asset(path)
        if not isinstance(material, unreal.Material):
            raise TypeError(path)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew()
        )

    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
    # 카메라 기본 객체가 참조하는 기존 에셋은 노드를 제자리에서 갱신한다.
    nodes = EDITOR.get_material_expressions(material)
    outline = next((node for node in nodes if isinstance(node, unreal.MaterialExpressionCustom)), None)
    textures = [node for node in nodes if isinstance(node, unreal.MaterialExpressionSceneTexture)]
    if outline is None:
        outline = EDITOR.create_material_expression(material, unreal.MaterialExpressionCustom, -280, 0)
    outline.set_editor_property("description", "Monster Hover Outline")
    outline.set_editor_property("code", OUTLINE_CODE)
    outline.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    sources = [
        ("Scene", unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0),
        ("Center", unreal.SceneTextureId.PPI_CUSTOM_STENCIL),
    ]
    if list(EDITOR.get_material_expression_input_names(outline)) != [name for name, _ in sources]:
        inputs = []
        for name, _ in sources:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            inputs.append(pin)
        outline.set_editor_property("inputs", inputs)
    for index, (name, texture_id) in enumerate(sources):
        if index < len(textures):
            texture = textures[index]
        else:
            texture = EDITOR.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -600, index * 200)
        texture.set_editor_property("scene_texture_id", texture_id)
        if not EDITOR.connect_material_expressions(texture, "Color", outline, name):
            raise RuntimeError(f"Cannot connect {name}")
    if not EDITOR.connect_material_property(outline, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("Cannot connect Emissive Color")

    errors = EDITOR.recompile_material(material)
    if errors:
        raise RuntimeError("\n".join(errors))
    stats = EDITOR.get_statistics(material)
    unreal.log(f"{path} | pixel shader instructions={stats.num_pixel_shader_instructions}, samplers={stats.num_samplers}")
    if stats.num_pixel_shader_instructions <= 0:
        raise RuntimeError("Compiled post-process pixel shader instructions are required")
    if not unreal.EditorAssetLibrary.save_loaded_asset(material, only_if_is_dirty=False):
        raise RuntimeError(f"Cannot save {path}")


generate()
