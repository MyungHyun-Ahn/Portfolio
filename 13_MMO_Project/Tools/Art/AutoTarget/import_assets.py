"""UnrealEditor-Cmd project -run=pythonscript -script=<absolute script> -EnablePlugins=PythonScriptPlugin -unattended -nop4"""
from pathlib import Path
import unreal as ue
D=Path(__file__).resolve().parent; ROOT='/Game/VFX/AutoTarget'; names=['SM_Sweep','SM_Pierce','SM_PierceCast']; A=ue.EditorAssetLibrary; L=ue.MaterialEditingLibrary; T=ue.AssetToolsHelpers.get_asset_tools(); mat_name='M_AutoTargetFlux'
# 이 폴더의 생성 메시 3개와 전용 머티리얼만 갱신한다.
ue.SystemLibrary.execute_console_command(None,'Interchange.FeatureFlags.Import.FBX 0')
meshes=[]
for n in names:
    t=ue.AssetImportTask();t.filename=str(D/(n+'.fbx'));t.destination_path=ROOT;t.destination_name=n;t.automated=True;t.save=False;t.replace_existing=True;t.replace_existing_settings=True
    o=ue.FbxImportUI();o.automated_import_should_detect_type=False;o.mesh_type_to_import=ue.FBXImportType.FBXIT_STATIC_MESH;o.import_mesh=True;o.import_materials=False;o.import_textures=False;o.import_as_skeletal=False
    s=o.static_mesh_import_data;s.auto_generate_collision=False;s.generate_lightmap_u_vs=False;s.combine_meshes=True;s.vertex_color_import_option=ue.VertexColorImportOption.REPLACE;s.convert_scene=True;s.force_front_x_axis=False;s.convert_scene_unit=True;t.options=o
    T.import_asset_tasks([t]);m=next(a for a in t.get_objects() if isinstance(a,ue.StaticMesh));meshes.append(m);b=m.get_bounding_box();print('MEASURE',n,b.min,b.max);assert m.get_name()==n
b=meshes[1].get_bounding_box();assert abs(b.max.x-600)<1 and abs(b.min.x)<1 and abs(b.max.y-b.min.y-150)<1,str(b)
m=A.load_asset(ROOT+'/'+mat_name) if A.does_asset_exist(ROOT+'/'+mat_name) else T.create_asset(mat_name,ROOT,ue.Material,ue.MaterialFactoryNew());L.delete_all_material_expressions(m);m.set_editor_property('two_sided',True);m.set_editor_property('blend_mode',ue.BlendMode.BLEND_TRANSLUCENT);m.set_editor_property('shading_model',ue.MaterialShadingModel.MSM_UNLIT)
def node(cls,x,y):return L.create_material_expression(m,cls,x,y)
p=node(ue.MaterialExpressionScalarParameter,-600,120);p.set_editor_property('parameter_name','Phase');p.set_editor_property('default_value',.5)
uv=node(ue.MaterialExpressionTextureCoordinate,-600,280);vert=node(ue.MaterialExpressionVertexColor,-600,-100)
# UV.x를 따라 전면이 열리고 마지막에는 잔광이 사라진다.
def link(src,out,dst,pin):
    assert L.connect_material_expressions(src,out,dst,pin),pin
axis=node(ue.MaterialExpressionComponentMask,-500,280);axis.set_editor_property('r',True);link(uv,'',axis,'')
width=node(ue.MaterialExpressionComponentMask,-500,450);width.set_editor_property('g',True);link(uv,'',width,'')
delta=node(ue.MaterialExpressionSubtract,-280,150);link(p,'',delta,'A');link(axis,'',delta,'B')
remain=node(ue.MaterialExpressionSubtract,-70,350);link(width,'',remain,'A');link(delta,'',remain,'B')
minimum=node(ue.MaterialExpressionMin,120,210);link(delta,'',minimum,'A');link(remain,'',minimum,'B')
edge=node(ue.MaterialExpressionMultiply,320,210);edge.set_editor_property('const_b',85.);link(minimum,'',edge,'A');custom=node(ue.MaterialExpressionSaturate,490,210);link(edge,'',custom,'')
mult=node(ue.MaterialExpressionMultiply,-280,-110);mult.set_editor_property('const_b',2.6);assert L.connect_material_expressions(vert,'',mult,'A');assert L.connect_material_property(mult,'',ue.MaterialProperty.MP_EMISSIVE_COLOR);assert L.connect_material_property(custom,'',ue.MaterialProperty.MP_OPACITY);L.recompile_material(m)
for mesh in meshes:
    assert len(mesh.static_materials)==1;mesh.set_material(0,m)
for obj in [m,*meshes]:assert A.save_loaded_asset(obj,False)
print('AUTOTARGET_IMPORT_OK')
