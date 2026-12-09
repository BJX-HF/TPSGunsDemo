import unreal
for p in ['/Game/Characters/Heroes/Mannequin/Rig/IK_Mannequin','/Game/Characters/Heroes/Mannequin/Rig/RTG_Mannequin']:
 o=unreal.load_object(None,p); print('OBJ',p,o.get_class().get_name() if o else None)
 if isinstance(o,unreal.IKRigDefinition):
  c=unreal.IKRigController.get_controller(o); print('chains',c.get_retarget_chains()); print('roots',[c.get_root_bone(i) for i in range(c.get_num_solvers())])
 if isinstance(o,unreal.IKRetargeter):
  c=unreal.IKRetargeterController.get_controller(o); print('IKRIG',c.get_ik_rig())
