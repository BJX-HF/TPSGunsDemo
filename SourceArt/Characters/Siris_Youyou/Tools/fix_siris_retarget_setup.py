"""Configure the Siris retarget skeleton explicitly for UE 5.8."""
import unreal

base='/Game/Characters/Siris_Youyou'
rig=unreal.load_asset(base+'/Rig/IKR_Siris_Youyou')
ic=unreal.IKRigController.get_controller(rig)
source_path=base+'/Rig/IKR_Manny_SirisSource'
source_rig=unreal.load_asset(source_path) if unreal.EditorAssetLibrary.does_asset_exist(source_path) else unreal.EditorAssetLibrary.duplicate_asset('/Game/Characters/Heroes/Mannequin/Rig/IK_Mannequin',source_path)
source_ic=unreal.IKRigController.get_controller(source_rig)
# Only this retargeter needs ankle-ended chains. Never edit Lyra's shared rig.
for side,suffix in [('Left','l'),('Right','r')]:
    source_ic.set_retarget_chain_end_bone(side+'Leg','foot_'+suffix)
    if side+'Toe' not in {str(c.chain_name) for c in source_ic.get_retarget_chains()}:
        source_ic.add_retarget_chain(side+'Toe','ball_'+suffix,'ball_'+suffix,'')
unreal.EditorAssetLibrary.save_loaded_asset(source_rig,False)
assert ic.set_retarget_root('腰')
ic.set_retarget_chain_start_bone('Spine','上半身')
ic.set_retarget_chain_end_bone('Root','全ての親')
# The imported MMD rig has no UE goals or solver. Give each limb its own solver.
for i in reversed(range(ic.get_num_solvers())):
    ic.remove_solver(i)
for chain,start,end,goal in [('LeftLeg','足D_L','足首D_L','LeftFootIK'),('RightLeg','足D_R','足首D_R','RightFootIK'),('LeftArm','腕_L','手首_L','LeftHandIK'),('RightArm','腕_R','手首_R','RightHandIK')]:
    # MMD's non-D leg bones are controls with no skin weights. Animate the deform chain.
    ic.set_retarget_chain_start_bone(chain,start)
    # Chain endpoint and IK goal must refer to the same ankle/wrist.
    ic.set_retarget_chain_end_bone(chain,end)
    if not ic.get_goal(goal):
        ic.add_new_goal(goal,end)
    else:
        ic.set_goal_bone(goal,end)
        assert str(ic.get_bone_for_goal(goal))==end
    index=ic.add_solver('/Script/IKRig.IKRigLimbSolver')
    assert index >= 0
    assert ic.connect_goal_to_solver(goal,index)
    # Include the clavicle in arm IK so the shorter Siris arms can reach the
    # rifle foregrip in crouched poses without stretching the forearm bones.
    solver_start='肩P_'+end[-1] if 'Arm' in chain else start
    assert ic.set_start_bone(solver_start,index)
    solver=ic.get_solver_controller(index)
    solver_settings=solver.get_solver_settings()
    solver_settings.set_editor_property('max_iterations',32)
    solver.set_solver_settings(solver_settings)
    ic.set_retarget_chain_goal(chain,goal)
# Include gripping fingers so Lyra weapon poses also reach the replacement hands.
existing={str(c.chain_name) for c in ic.get_retarget_chains()}
for side,suffix in [('Left','L'),('Right','R')]:
    if side+'Toe' not in existing:
        ic.add_retarget_chain(side+'Toe','足先EX_'+suffix,'足先EX_'+suffix,'')
    for twist in ['腕捩_','手捩_']:
        ic.set_bone_excluded(twist+suffix,True)
    for name,start,end in [('Thumb','親指０','親指２'),('Index','人指１','人指３'),('Middle','中指１','中指３'),('Ring','薬指１','薬指３'),('Pinky','小指１','小指３')]:
        chain=side+name
        if chain not in existing:
            ic.add_retarget_chain(chain,start+'_'+suffix,end+'_'+suffix,'')
unreal.EditorAssetLibrary.save_loaded_asset(rig,False)

rtg=unreal.load_asset(base+'/Animations/RTG_Siris_Youyou')
rc=unreal.IKRetargeterController.get_controller(rtg)
rc.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE,source_rig)
# Earlier scripts appended default operations repeatedly and left pelvis unset.
rc.remove_all_ops()
rc.add_default_ops()
rc.set_preview_mesh(unreal.RetargetSourceOrTarget.SOURCE,unreal.load_asset('/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny'))
for i in range(rc.get_num_retarget_ops()):
    op=rc.get_op_controller(i)
    if isinstance(op,unreal.IKRetargetPelvisMotionController):
        op.set_source_pelvis_bone('pelvis')
        op.set_target_pelvis_bone('腰')
    if isinstance(op,unreal.IKRetargetRootMotionController):
        op.set_source_root_bone('root')
        op.set_target_root_bone('全ての親')
        op.set_target_pelvis_bone('腰')
for chain in ic.get_retarget_chains():
    name=chain.chain_name
    assert rc.set_source_chain(name,name), name
    assert str(rc.get_source_chain(name))==str(name)
rc.reset_retarget_pose(rc.get_current_retarget_pose_name(unreal.RetargetSourceOrTarget.TARGET),[],unreal.RetargetSourceOrTarget.TARGET)
rc.auto_align_all_bones(unreal.RetargetSourceOrTarget.TARGET)
# Auto-alignment flattens the high-heel reference foot by about 40 degrees.
# Keep the authored lower-body stance; only transfer animation deltas.
for bone in ['腰']+[name+'_'+side for side in ['L','R'] for name in ['足D','ひざD','足首D','足先EX']]:
    rc.set_rotation_offset_for_retarget_pose_bone(bone,unreal.Quat(0,0,0,1),unreal.RetargetSourceOrTarget.TARGET)

# Start from Lyra's final wrist positions, retaining Siris's bone-axis rotation
# conversion. The following scale/offset matches CosmeticWeaponDriver sockets.
run_name=next(rc.get_op_name(i) for i in range(rc.get_num_retarget_ops()) if isinstance(rc.get_op_controller(i),unreal.IKRetargetRunIKRigController))
blend_index=rc.add_retarget_op('/Script/IKRig.IKRetargetBlendToSourceOp')
blend_name=rc.get_op_name(blend_index)
rc.set_parent_op_by_name(blend_name,run_name)
blend=rc.get_op_controller(rc.get_index_of_op_by_name(blend_name))
settings=blend.get_settings()
chains=[]
for name in ['LeftArm','RightArm','LeftLeg','RightLeg']:
    chain=unreal.IKRetargetBlendToSourceChainSettings()
    chain.target_chain_name=name
    chain.blend_to_source=1.0
    chain.rotation_alpha=0.0
    chains.append(chain)
settings.chains=chains
blend.set_settings(settings)

# Match the cosmetic weapon driver's uniform transform. Feet retain full size.
scale_index=rc.add_retarget_op('/Script/IKRig.IKRetargetScaleGoalsOp')
scale_name=rc.get_op_name(scale_index)
rc.set_parent_op_by_name(scale_name,run_name)
scale=rc.get_op_controller(rc.get_index_of_op_by_name(scale_name))
settings=scale.get_settings()
chains=[]
for name in ['LeftArm','RightArm']:
    chain=unreal.IKRetargetScaleGoalsChainSettings()
    chain.target_chain_name=name
    chain.scale_horizontal=0.82
    chain.scale_vertical=0.82
    chains.append(chain)
settings.chains=chains
scale.set_settings(settings)

# The ankle in a high-heel mesh is higher above the sole than Manny's ankle.
# Preserve that clearance while following Lyra's planted-foot IK displacement.
offset_index=rc.add_retarget_op('/Script/IKRig.IKRetargetOffsetGoalsOp')
offset_name=rc.get_op_name(offset_index)
rc.set_parent_op_by_name(offset_name,run_name)
offset=rc.get_op_controller(rc.get_index_of_op_by_name(offset_name))
settings=offset.get_settings()
chains=[]
for name in ['LeftLeg','RightLeg','LeftArm','RightArm']:
    chain=unreal.IKRetargetOffsetGoalsChainSettings()
    chain.target_chain_name=name
    chain.global_translation_offset=unreal.Vector(0,0,12.0 if 'Arm' in name else 7.322)
    chains.append(chain)
settings.chains=chains
offset.set_settings(settings)
assert unreal.EditorAssetLibrary.save_loaded_asset(rtg,False)
print('SIRIS_RETARGET_SETUP_FIXED',rc.get_num_retarget_ops(),len(ic.get_retarget_chains()))
