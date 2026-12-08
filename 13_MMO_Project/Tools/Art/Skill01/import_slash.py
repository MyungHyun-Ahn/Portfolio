import unreal as u
from pathlib import Path
folder='/Game/VFX/Skills/Skill01'
source=Path(__file__).resolve().parent/'GC_Skill01_Slash.abc'
assert not u.EditorAssetLibrary.does_asset_exist(folder+'/GC_Skill01_Slash')
a=u.AssetImportTask();a.filename=str(source);a.destination_path=folder;a.automated=True;a.save=False
o=u.AbcImportSettings();o.import_type=u.AlembicImportType.GEOMETRY_CACHE;o.sampling_settings.frame_start=1;o.sampling_settings.frame_end=19;a.options=o
tools=u.AssetToolsHelpers.get_asset_tools();tools.import_asset_tasks([a]); g=a.get_objects()[0]; print('CACHE',g,g.get_editor_property('material_slot_names'))
colors={'Wake':(.022,.34,.65),'Edge':(1.8,2.4,2.6),'Echo':(.02,.64,.93),'Ember':(2.1,.75,.12),'Splinter':(.95,.38,.08)}
slots=list(g.get_editor_property('material_slot_names'));assert set(map(str,slots))==set(colors)
mats=[]
for slot in slots:
    name=str(slot);mat=tools.create_asset('M_Skill01_'+name,folder,u.Material,u.MaterialFactoryNew());mat.set_editor_property('two_sided',True);mat.set_editor_property('shading_model',u.MaterialShadingModel.MSM_UNLIT);lib=u.MaterialEditingLibrary;node=lib.create_material_expression(mat,u.MaterialExpressionConstant3Vector,-240,0);node.constant=u.LinearColor(*colors[name],1);assert lib.connect_material_property(node,'',u.MaterialProperty.MP_EMISSIVE_COLOR);lib.set_material_usage(mat,u.MaterialUsage.MATUSAGE_GEOMETRY_CACHE);lib.recompile_material(mat);assert u.EditorAssetLibrary.save_loaded_asset(mat);mats.append(mat)
g.set_editor_property('materials',mats);assert u.EditorAssetLibrary.save_loaded_asset(g,False)
