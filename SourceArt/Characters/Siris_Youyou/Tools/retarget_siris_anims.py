import unreal
from pathlib import Path
BASE='/Game/Characters/Siris_Youyou'; folder=BASE+'/Animations'; mesh=unreal.load_object(None,BASE+'/Mesh/SK_Siris_Youyou'); rig=unreal.load_object(None,BASE+'/Rig/IKR_Siris_Youyou'); src_rig=unreal.load_object(None,'/Game/Characters/Heroes/Mannequin/Rig/IK_Mannequin'); srcmesh=unreal.load_object(None,'/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny')
rtg=unreal.load_object(None,folder+'/RTG_Siris_Youyou')
if not rtg:
 f=unreal.IKRetargetFactory(); rtg=unreal.AssetToolsHelpers.get_asset_tools().create_asset('RTG_Siris_Youyou',folder,unreal.IKRetargeter,f); print('RTG_CREATED',rtg)
rc=unreal.IKRetargeterController.get_controller(rtg)
rc.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE,src_rig); rc.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET,rig); rc.set_preview_mesh(unreal.RetargetSourceOrTarget.TARGET,mesh)
# Configure once with explicit deform-bone mappings; never append duplicate default ops.
setup=Path(unreal.Paths.project_dir())/'SourceArt/Characters/Siris_Youyou/Tools/fix_siris_retarget_setup.py'
exec(compile(setup.read_text(encoding='utf-8'),str(setup),'exec'),{})
unreal.EditorAssetLibrary.save_asset(rtg.get_path_name())
assets=[]
for p in unreal.EditorAssetLibrary.list_assets('/Game/Characters/Heroes/Mannequin/Animations/Actions',True,False):
 o=unreal.load_object(None,p)
 if isinstance(o,unreal.AnimSequence): assets.append(unreal.EditorAssetLibrary.find_asset_data(p))
print('SOURCE_ANIMS',len(assets))
if assets:
 inp=unreal.IKRetargetBatchOperationInputs(); inp.set_editor_property('assets_to_retarget',assets); inp.set_editor_property('source_mesh',srcmesh); inp.set_editor_property('target_mesh',mesh); inp.set_editor_property('ik_retarget_asset',rtg); inp.set_editor_property('target_path',BASE+'/Animations/Retargeted'); inp.set_editor_property('suffix','_Siris_Youyou'); inp.set_editor_property('overwrite_existing_files',True); inp.set_editor_property('include_referenced_assets',False)
 try:
  out=unreal.IKRetargetBatchOperation.run_batch_retarget(inp); print('RETARGETED',len(out))
 except Exception as e: print('RETARGET_ERR',repr(e))
print('RETARGET_BATCH_DONE')

for ad in out:
    try: unreal.EditorAssetLibrary.save_asset(ad.get_asset().get_path_name())
    except Exception as e: print('SAVE_OUT_ERR',e)
print('RETARGET_SAVED',len(out))

