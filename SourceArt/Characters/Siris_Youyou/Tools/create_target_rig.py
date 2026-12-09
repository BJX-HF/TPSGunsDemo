import unreal
from pathlib import Path
folder='/Game/Characters/Siris_Youyou/Rig'; mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
unreal.EditorAssetLibrary.make_directory(folder)
rig=unreal.load_object(None,folder+'/IKR_Siris_Youyou')
if rig: unreal.EditorAssetLibrary.delete_asset(rig.get_path_name()); rig=None
rig=unreal.IKRigDefinitionFactory.create_new_ik_rig_asset(folder,'IKR_Siris_Youyou')
c=unreal.IKRigController.get_controller(rig); c.set_skeletal_mesh(mesh)
# add chains, then apply basic limb solver
chains=[('Root','全ての親','センター',''),('Spine','腰','上半身2',''),('Neck','首','首',''),('Head','頭','頭',''),('LeftLeg','足_L','足首_L','LeftFootIK'),('RightLeg','足_R','足首_R','RightFootIK'),('LeftClavicle','肩P_L','肩_L',''),('RightClavicle','肩P_R','肩_R',''),('LeftArm','腕_L','手首_L','LeftHandIK'),('RightArm','腕_R','手首_R','RightHandIK')]
for n,s,e,g in chains:
 try: print('CHAIN',n,c.add_retarget_chain(n,s,e,g))
 except Exception as ex: print('CHAIN_ERR',n,repr(ex))
try: print('SOLVER',c.add_solver(unreal.IKRigFullBodyIKSolver()))
except Exception as ex: print('SOLVER_ERR',repr(ex))
unreal.EditorAssetLibrary.save_asset(rig.get_path_name())
print('TARGET_RIG_DONE',rig)
