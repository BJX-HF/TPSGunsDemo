import unreal
from pathlib import Path
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
folder='/Game/Characters/Siris_Youyou/Rig'
unreal.EditorAssetLibrary.make_directory(folder)
rig=unreal.load_object(None,folder+'/IKR_Siris_Youyou')
if not rig:
 rig=unreal.IKRigDefinitionFactory.create_new_ik_rig_asset(folder,'IKR_Siris_Youyou')
ctrl=unreal.IKRigController.get_controller(rig)
ctrl.set_skeletal_mesh(mesh)
ok=ctrl.apply_auto_generated_retarget_definition()
ctrl.set_editor_property('preview_mesh',mesh) if False else None
unreal.EditorAssetLibrary.save_asset(rig.get_path_name())
print('RIG_CREATE_DONE',ok,len(ctrl.get_retarget_chains()))
print('RIG_CREATE_DONE',ok,ctrl.get_retarget_chains())
