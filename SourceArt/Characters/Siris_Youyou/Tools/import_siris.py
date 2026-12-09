import unreal
from pathlib import Path
FBX = r'D:\TPSGunsDemo\TPSGunsDemo\SourceArt\Characters\Siris_Youyou\Converted\SK_Siris_Youyou.fbx'
DEST = '/Game/Characters/Siris_Youyou/Mesh'
unreal.EditorAssetLibrary.make_directory(DEST)
ui = unreal.FbxImportUI()
ui.set_editor_property('import_mesh', True)
ui.set_editor_property('import_as_skeletal', True)
ui.set_editor_property('skeleton', None)
ui.set_editor_property('create_physics_asset', True)
ui.set_editor_property('import_materials', True)
ui.set_editor_property('import_textures', True)
ui.set_editor_property('automated_import_should_detect_type', False)
ui.set_editor_property('mesh_type_to_import', unreal.FBXImportType.FBXIT_SKELETAL_MESH)
# animation off; source mesh only
ui.set_editor_property('import_animations', False)
task = unreal.AssetImportTask()
task.set_editor_property('filename', FBX)
task.set_editor_property('destination_path', DEST)
task.set_editor_property('destination_name', 'SK_Siris_Youyou')
task.set_editor_property('replace_existing', True)
task.set_editor_property('automated', True)
task.set_editor_property('save', True)
task.set_editor_property('options', ui)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
print('IMPORT_DONE', task.get_editor_property('imported_object_paths'))
