import unreal, os
from pathlib import Path
BASE='/Game/Characters/Siris_Youyou'; TEXT='/Game/Characters/Siris_Youyou/Textures'; MAT='/Game/Characters/Siris_Youyou/Materials'; root=Path(r'D:/TPSGunsDemo/TPSGunsDemo/SourceArt/Characters/Siris_Youyou/Converted')
lib=unreal.EditorAssetLibrary; tools=unreal.AssetToolsHelpers.get_asset_tools()
lib.make_directory(TEXT); lib.make_directory(MAT)
# Import source textures into a stable project folder.
texture_sources={'T_Siris_Face':'脸.png','T_Siris_Skin':'皮肤.png','T_Siris_Clothes':'衣服.png','T_Siris_Hair':'头发.png','T_Siris_Eyes':'眼睛.png','T_Siris_Eyes1':'眼睛1.png','T_Siris_Expression':'表情.png'}
for name,file in texture_sources.items():
 path=TEXT+'/'+name; src=str(root/file)
 if not lib.does_asset_exist(path):
  task=unreal.AssetImportTask(); task.set_editor_property('filename',src); task.set_editor_property('destination_path',TEXT); task.set_editor_property('destination_name',name); task.set_editor_property('replace_existing',True); task.set_editor_property('automated',True); task.set_editor_property('save',True); tools.import_asset_tasks([task]); print('IMPORTED',name,task.get_editor_property('imported_object_paths'))
# Create a simple valid material parent with a texture parameter and masked alpha.
master=lib.load_asset(MAT+'/M_Siris_Youyou_Master')
if not master:
 f=unreal.MaterialFactoryNew(); master=tools.create_asset('M_Siris_Youyou_Master',MAT,unreal.Material,f); print('MASTER_CREATED',master)
if not master: raise RuntimeError('master material create failed')
master.set_editor_property('used_with_skeletal_mesh', True)
try: master.set_editor_property('blend_mode',unreal.BlendMode.BLEND_MASKED)
except Exception: pass
try: master.set_editor_property('two_sided',True)
except Exception: pass
try: master.set_editor_property('opacity_mask_clip_value',0.25)
except Exception: pass
# Rebuild expressions deterministically.
unreal.MaterialEditingLibrary.delete_all_material_expressions(master)
tex=unreal.MaterialEditingLibrary.create_material_expression(master,unreal.MaterialExpressionTextureSampleParameter2D,-400,0); tex.set_editor_property('parameter_name','BaseColorTex'); tex.set_editor_property('desc','Siris imported base color')
tex.set_editor_property('texture', lib.load_asset(TEXT+'/T_Siris_Clothes'))
try: unreal.MaterialEditingLibrary.connect_material_property(tex,'RGB',unreal.MaterialProperty.MP_BASE_COLOR)
except Exception as e: print('BASE_CONNECT_ERR',repr(e))
try: unreal.MaterialEditingLibrary.connect_material_property(tex,'A',unreal.MaterialProperty.MP_OPACITY_MASK)
except Exception as e: print('ALPHA_CONNECT_ERR',repr(e))
rough=unreal.MaterialEditingLibrary.create_material_expression(master,unreal.MaterialExpressionScalarParameter,-400,220); rough.set_editor_property('parameter_name','Roughness'); rough.set_editor_property('default_value',0.62)
try: unreal.MaterialEditingLibrary.connect_material_property(rough,'',unreal.MaterialProperty.MP_ROUGHNESS)
except Exception as e: print('ROUGH_CONNECT_ERR',repr(e))
unreal.MaterialEditingLibrary.recompile_material(master); lib.save_asset(master.get_path_name())
# Map imported slots to the matching source texture. Accessories use clothes; face/skin/eyes keep their own maps.
texmap={
 '脸':'T_Siris_Face','眉毛':'T_Siris_Face','牙齿':'T_Siris_Face','舌头':'T_Siris_Face','口腔':'T_Siris_Face','眼白':'T_Siris_Eyes','眼睛':'T_Siris_Eyes','表情':'T_Siris_Expression','头发':'T_Siris_Hair','头发1':'T_Siris_Hair','皮肤':'T_Siris_Skin','衣服':'T_Siris_Clothes','裤子':'T_Siris_Clothes','裙饰':'T_Siris_Clothes','手套':'T_Siris_Clothes','手环':'T_Siris_Clothes','臂饰':'T_Siris_Clothes','头饰':'T_Siris_Clothes','脖饰':'T_Siris_Clothes','裤子饰':'T_Siris_Clothes','鞋子边':'T_Siris_Clothes','裤子图案':'T_Siris_Clothes','裙带':'T_Siris_Clothes','外套环':'T_Siris_Clothes','外套边':'T_Siris_Clothes','外套':'T_Siris_Clothes','外套+':'T_Siris_Clothes'}
mesh=lib.load_asset(BASE+'/Mesh/SK_Siris_Youyou'); phys=lib.load_asset(BASE+'/Mesh/SK_Siris_Youyou_PhysicsAsset'); mesh.set_editor_property('physics_asset',phys)
materials=list(mesh.get_editor_property('materials'))
for i,slot in enumerate(materials):
 name=str(slot.get_editor_property('material_slot_name')); mpath=BASE+'/Mesh/'+name; mi=lib.load_asset(mpath)
 if not mi: print('MISSING_MI',name); continue
 unreal.MaterialEditingLibrary.set_material_instance_parent(mi,master)
 tname=texmap.get(name,'T_Siris_Clothes'); texasset=lib.load_asset(TEXT+'/'+tname)
 if texasset: unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(mi,'BaseColorTex',texasset)
 unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(mi,'Roughness',0.62)
 lib.save_asset(mi.get_path_name()); slot.set_editor_property('material_interface',mi); print('MATERIAL_FIXED',name,'->',tname)
mesh.set_editor_property('materials',materials); lib.save_asset(mesh.get_path_name()); print('MESH_SAVED_PHYS',mesh.get_editor_property('physics_asset').get_path_name())
