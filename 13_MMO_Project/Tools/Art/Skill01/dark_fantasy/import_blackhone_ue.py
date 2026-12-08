"""Optional Unreal Editor Python. Requires separate user authorization to run. Never replaces existing assets."""
import json
from pathlib import Path
import unreal as u
D=Path(__file__).resolve().parent
spec=json.loads((D/'look.json').read_text()); folder='/Game/VFX/Skills/Skill01/DarkFantasy'; base='GC_Skill01_BlackHone'; source=D/(base+'.abc'); assert source.is_file()
lib=u.MaterialEditingLibrary; assets=u.EditorAssetLibrary; tools=u.AssetToolsHelpers.get_asset_tools()
for name in [base]+['M_BlackHone_'+n for n in spec]:
 if assets.does_asset_exist(folder+'/'+name):raise RuntimeError('Refusing overwrite: '+name)
t=u.AssetImportTask();t.filename=str(source);t.destination_path=folder;t.automated=True;t.save=False;t.replace_existing=False
opts=u.AbcImportSettings();opts.import_type=u.AlembicImportType.GEOMETRY_CACHE;opts.sampling_settings.frame_start=1;opts.sampling_settings.frame_end=19;opts.material_settings.create_materials=False;opts.material_settings.find_materials=False;t.options=opts
tools.import_asset_tasks([t]);cache=next(x for x in t.get_objects() if isinstance(x,u.GeometryCache));slots=list(map(str,cache.get_editor_property('material_slot_names')));assert set(slots)==set(spec),slots
made={};MP=u.MaterialProperty
for n,(rgb,metal,rough,alpha) in spec.items():
 m=tools.create_asset('M_BlackHone_'+n,folder,u.Material,u.MaterialFactoryNew());m.set_editor_property('two_sided',True)
 if alpha<1:m.set_editor_property('blend_mode',u.BlendMode.BLEND_TRANSLUCENT)
 color=lib.create_material_expression(m,u.MaterialExpressionConstant3Vector,-320,0);color.constant=u.LinearColor(*rgb,1);assert lib.connect_material_property(color,'',MP.MP_BASE_COLOR)
 for i,(p,val) in enumerate([(MP.MP_METALLIC,metal),(MP.MP_ROUGHNESS,rough)]+([(MP.MP_OPACITY,alpha)] if alpha<1 else [])):
  node=lib.create_material_expression(m,u.MaterialExpressionConstant,-320,140+100*i);node.set_editor_property('r',val);assert lib.connect_material_property(node,'',p)
 lib.set_material_usage(m,u.MaterialUsage.MATUSAGE_GEOMETRY_CACHE);lib.recompile_material(m);made[n]=m
cache.set_editor_property('materials',[made[n] for n in slots]);assert all(assets.save_loaded_asset(x,False) for x in [*made.values(),cache])
