import unreal
from pathlib import Path
for p in ['/Game/Characters/Heroes/Mannequin/Rig/IK_Mannequin','/Game/Characters/Heroes/Mannequin/Rig/RTG_Mannequin']:
 o=unreal.load_object(None,p); print(p,o,o.get_class().get_name() if o else None)
 if isinstance(o,unreal.IKRigDefinition):
  c=unreal.IKRigController.get_controller(o); print('root',c.get_root_bone(),'chains',c.get_retarget_chains())
 if isinstance(o,unreal.IKRetargeter):
  c=unreal.IKRetargeterController.get_controller(o); print('rig',c.get_ik_rig())
