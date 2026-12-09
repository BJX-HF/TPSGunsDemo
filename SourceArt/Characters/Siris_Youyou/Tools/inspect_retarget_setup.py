import unreal
from pathlib import Path
lines=[]
rtg=unreal.load_asset('/Game/Characters/Siris_Youyou/Animations/RTG_Siris_Youyou')
rc=unreal.IKRetargeterController.get_controller(rtg)
lines.append('RC_API '+str([x for x in dir(rc) if any(k in x for k in ['chain','op','pelvis'])]))
for side in [unreal.RetargetSourceOrTarget.SOURCE,unreal.RetargetSourceOrTarget.TARGET]:
    rig=rc.get_ik_rig(side)
    ic=unreal.IKRigController.get_controller(rig)
    lines.append('RIG '+str(side)+' '+str(rig))
    lines.append('ROOT '+str(ic.get_retarget_root()))
    lines.append('CHAINS '+str(ic.get_retarget_chains()))
    lines.append('RIG_API '+str([x for x in dir(ic) if any(k in x for k in ['goal','solver','retarget'])]))
for i in range(rc.get_num_retarget_ops()):
    name=rc.get_op_name(i)
    lines.append('OP '+str(i)+' '+str(name))
    op=rc.get_op_controller(i)
    lines.append('OP_CONTROLLER '+str(op))
    lines.append('OP_API '+str([x for x in dir(op) if not x.startswith('_')]))
    try: lines.append('OP_SETTINGS '+str(op.get_settings()))
    except Exception as e: lines.append('SETTINGS_ERR '+str(e))
Path(unreal.Paths.project_saved_dir(),'SirisRetargetSetup.txt').write_text('\n'.join(lines),encoding='utf-8')
