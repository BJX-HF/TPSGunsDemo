import unreal
BASE='/Game/Characters/Siris_Youyou'; mesh=unreal.load_object(None,BASE+'/Mesh/SK_Siris_Youyou'); rig=unreal.load_object(None,BASE+'/Rig/IKR_Siris_Youyou'); rtg=unreal.load_object(None,BASE+'/Animations/RTG_Siris_Youyou'); srcmesh=unreal.load_object(None,'/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny')
if not all([mesh,rig,rtg,srcmesh]): raise RuntimeError('missing retarget assets')
paths=['/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/MM_Unarmed_Idle_Ready','/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/MM_Unarmed_Jog_Fwd','/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/MM_Unarmed_Jog_Bwd','/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/MM_Unarmed_Jog_Left','/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/MM_Unarmed_Jog_Right']
assets=[]
for p in paths:
 a=unreal.load_object(None,p)
 if not a: raise RuntimeError('missing '+p)
 assets.append(unreal.EditorAssetLibrary.find_asset_data(p))
inp=unreal.IKRetargetBatchOperationInputs(); inp.set_editor_property('assets_to_retarget',assets); inp.set_editor_property('source_mesh',srcmesh); inp.set_editor_property('target_mesh',mesh); inp.set_editor_property('ik_retarget_asset',rtg); inp.set_editor_property('target_path',BASE+'/Animations/Retargeted'); inp.set_editor_property('suffix','_Siris_Youyou'); inp.set_editor_property('overwrite_existing_files',True); inp.set_editor_property('include_referenced_assets',False)
out=unreal.IKRetargetBatchOperation.run_batch_retarget(inp)
for ad in out:
 try: unreal.EditorAssetLibrary.save_asset(ad.get_asset().get_path_name())
 except Exception as e: print('SAVE_ERR',e)
print('RETARGET_LOCOMOTION_DONE',len(out),[ad.get_asset().get_path_name() for ad in out])
