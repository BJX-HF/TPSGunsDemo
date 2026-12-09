import unreal
from pathlib import Path
lines=[]
rc=unreal.IKRetargeterController.get_controller(unreal.load_asset('/Game/Characters/Siris_Youyou/Animations/RTG_Siris_Youyou'))
for side in [unreal.RetargetSourceOrTarget.SOURCE,unreal.RetargetSourceOrTarget.TARGET]:
    rig=rc.get_ik_rig(side)
    ic=unreal.IKRigController.get_controller(rig)
    lines.append(str(side))
    for c in ic.get_retarget_chains():
        n=c.chain_name
        lines.append(f'{n}: {ic.get_retarget_chain_start_bone(n)} -> {ic.get_retarget_chain_end_bone(n)} goal={ic.get_retarget_chain_goal(n)}')
    lines.append('POSE '+str(rc.get_current_retarget_pose(side)))
    for i in range(ic.get_num_solvers()):
        lines.append('SOLVER '+str(ic.get_solver_controller(i).get_solver_settings()))
for i in range(rc.get_num_retarget_ops()):
    op=rc.get_op_controller(i)
    lines.append('OP '+str(rc.get_op_name(i))+' '+str(op.get_settings()))
for mesh_path,bones in [('/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou',['腰','足D_L','ひざD_L','足首D_L','足先EX_L','腕_L','ひじ_L','手首_L','人指１_L','中指１_L']),('/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny',['pelvis','thigh_l','calf_l','foot_l','ball_l','upperarm_l','lowerarm_l','hand_l','index_01_l','middle_01_l'])]:
    mod=unreal.SkeletonModifier(); mod.set_skeletal_mesh(unreal.load_asset(mesh_path))
    for b in bones:
        lines.append(f'BONE {b} REF {mod.get_bone_transform(b,True)} OFFSET {rc.get_rotation_offset_for_retarget_pose_bone(b,unreal.RetargetSourceOrTarget.TARGET if "Siris" in mesh_path else unreal.RetargetSourceOrTarget.SOURCE)}')
Path(unreal.Paths.project_saved_dir(),'SirisContactProbe.txt').write_text('\n'.join(lines),encoding='utf-8')
