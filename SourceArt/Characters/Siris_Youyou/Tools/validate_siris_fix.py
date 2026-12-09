"""Assert player-only cosmetics and the original Lyra animation driver after reload."""
import unreal
from pathlib import Path

base='/Game/Characters/Siris_Youyou'
lines=[]
failed=[]
def check(name,condition,detail=''):
    lines.append(f"{'PASS' if condition else 'FAIL'} {name}: {detail}")
    if not condition: failed.append(name)
def path(obj): return obj.get_path_name() if obj else ''
def bp(asset):
    obj=unreal.load_asset(asset)
    unreal.BlueprintEditorLibrary.compile_blueprint(obj)
    check('Compile '+asset,'BS_UP_TO_DATE' in str(obj.status),str(obj.status))
    return obj

try:
    original=bp('/ShooterCore/Game/B_Hero_ShooterMannequin')
    hero=unreal.load_asset('/ShooterCore/Game/HeroData_ShooterGame')
    check('Shared Pawn restored',hero.get_editor_property('pawn_class')==original.generated_class())
    source=unreal.get_default_object(original.generated_class()).get_component_by_class(unreal.SkeletalMeshComponent)
    check('Invisible source mesh','SKM_Manny_Invis' in path(source.get_editor_property('skeletal_mesh')))
    driver=bp('/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base')
    check('Original Lyra anim class',source.get_editor_property('anim_class')==driver.generated_class())
    check('Offscreen bones refresh',source.get_editor_property('visibility_based_anim_tick_option')==unreal.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)
    graph_names=[g.get_name() for g in unreal.BlueprintEditorLibrary.list_graphs(driver)]
    check('Lyra state machines preserved',len(driver.get_nodes_of_class(unreal.AnimGraphNode_StateMachine))>0,str(graph_names))
    abp=bp(base+'/Animations/ABP_Siris_Youyou')
    retarget=abp.get_nodes_of_class(unreal.AnimGraphNode_RetargetPoseFromMesh)
    check('Runtime retarget',len(retarget)==1)
    check('No idle substitute',len(abp.get_nodes_of_class(unreal.AnimGraphNode_SequencePlayer))==0)
    check('Secondary motion retained',len(abp.get_nodes_of_class(unreal.AnimGraphNode_AnimDynamics))==31)
    if retarget:
        node=retarget[0].get_editor_property('node')
        check('Retarget asset bound','RTG_Siris_Youyou' in path(node.get_editor_property('ik_retargeter_asset')))
        check('Parent source mode',node.get_editor_property('retarget_from')==unreal.RetargetSourceMode.PARENT_SKELETAL_MESH_COMPONENT)
        check('Retarget output connected',len(retarget[0].find_output_pin('Pose').list_connected_pins())==1)
    part=bp(base+'/Blueprints/B_Siris_CharacterPart')
    selector=bp(base+'/Blueprints/B_Siris_PlayerAppearance')
    parts=unreal.get_default_object(selector.generated_class()).get_editor_property('character_parts')
    check('Player selects Siris',len(parts)==1 and parts[0].get_editor_property('part').get_editor_property('part_class')==part.generated_class(),str(parts))
    action=unreal.load_object(None,'/ShooterCore/Experiences/B_ShooterGame_Perf.Default__B_ShooterGame_Perf_C:GameFeatureAction_AddComponents_0')
    routes=[(path(e.get_editor_property('ActorClass')),path(e.get_editor_property('ComponentClass')),e.get_editor_property('bServerComponent')) for e in action.get_editor_property('ComponentList')]
    check('Player-only Siris route',sum('LyraPlayerController' in a and 'B_Siris_PlayerAppearance' in c and s for a,c,s in routes)==1,str(routes))
    check('Bot random original route',sum('LyraPlayerBotController' in a and 'B_PickRandomCharacter' in c and s for a,c,s in routes)==1)
    check('No shared appearance override',not any(a=='/Script/Engine.Controller' and ('Character' in c or 'Appearance' in c) for a,c,s in routes))
    mesh=unreal.load_asset(base+'/Mesh/SK_Siris_Youyou')
    check('Animation skeleton matches mesh',mesh.get_editor_property('skeleton')==abp.get_editor_property('target_skeleton'))
    modifier=unreal.SkeletonModifier()
    modifier.set_skeletal_mesh(mesh)
    root=modifier.get_bone_transform('SirisYouyou_Skeleton',False)
    check('Normalized root scale',abs(root.scale3d.x-1.0)<0.001,str(root))
    master=unreal.load_asset(base+'/Materials/M_Siris_Youyou_Master')
    check('Skeletal material usage',master.get_editor_property('used_with_skeletal_mesh'))
    slots=mesh.get_editor_property('materials')
    valid_materials=0
    for slot in slots:
        material=slot.get_editor_property('material_interface')
        texture=unreal.MaterialEditingLibrary.get_material_instance_texture_parameter_value(material,'BaseColorTex')
        valid_materials+=bool(material and material.get_editor_property('parent')==master and texture)
    check('All material slots bound',valid_materials==len(slots)==27,str(valid_materials))
    rig=unreal.load_asset(base+'/Rig/IKR_Siris_Youyou')
    ic=unreal.IKRigController.get_controller(rig)
    check('Pelvis configured',str(ic.get_retarget_root())=='腰')
    check('Four limb solvers',ic.get_num_solvers()==4)
    check('Weighted leg chains',str(ic.get_retarget_chain_start_bone('LeftLeg'))=='足D_L' and str(ic.get_retarget_chain_start_bone('RightLeg'))=='足D_R')
    rc=unreal.IKRetargeterController.get_controller(unreal.load_asset(base+'/Animations/RTG_Siris_Youyou'))
    check('No duplicate retarget operations',rc.get_num_retarget_ops()==8,str(rc.get_num_retarget_ops()))
    check('Player cosmetic opts into weapon fit','SirisWeaponFit' in [str(t) for t in unreal.get_default_object(part.generated_class()).get_editor_property('tags')])
    check('Dedicated source rig',path(rc.get_ik_rig(unreal.RetargetSourceOrTarget.SOURCE))==base+'/Rig/IKR_Manny_SirisSource.IKR_Manny_SirisSource')
    source_ic=unreal.IKRigController.get_controller(rc.get_ik_rig(unreal.RetargetSourceOrTarget.SOURCE))
    for side,suffix in [('Left','L'),('Right','R')]:
        check(side+' ankle chain and goal agree',str(ic.get_retarget_chain_end_bone(side+'Leg'))==str(ic.get_bone_for_goal(side+'FootIK'))=='足首D_'+suffix)
        check(side+' source ends at ankle',str(source_ic.get_retarget_chain_end_bone(side+'Leg'))=='foot_'+suffix.lower())
        q=rc.get_rotation_offset_for_retarget_pose_bone('足首D_'+suffix,unreal.RetargetSourceOrTarget.TARGET)
        check(side+' authored heel orientation',abs(q.w-1)<0.0001 and abs(q.x)+abs(q.y)+abs(q.z)<0.0001,str(q))
    blend_ops=[rc.get_op_controller(i) for i in range(rc.get_num_retarget_ops()) if isinstance(rc.get_op_controller(i),unreal.IKRetargetBlendToSourceController)]
    check('Single source-contact op',len(blend_ops)==1)
    if blend_ops:
        for c in blend_ops[0].get_settings().chains:
            check('Contact target '+str(c.target_chain_name),c.blend_to_source==1 and c.rotation_alpha==0)
    scale_ops=[rc.get_op_controller(i) for i in range(rc.get_num_retarget_ops()) if isinstance(rc.get_op_controller(i),unreal.IKRetargetScaleGoalsController)]
    check('Single weapon scale op',len(scale_ops)==1)
    if scale_ops:
        for c in scale_ops[0].get_settings().chains:
            expected=0.82 if 'Arm' in str(c.target_chain_name) else 1.0
            check('Weapon goal scale '+str(c.target_chain_name),abs(c.scale_horizontal-expected)<0.0001 and abs(c.scale_vertical-expected)<0.0001)
    for chain in ic.get_retarget_chains():
        name=chain.chain_name
        check('Chain '+str(name),str(rc.get_source_chain(name))==str(name))
    for label in ['B_Manny','B_Quinn','B_PickRandomCharacter']:
        bp('/Game/Characters/Cosmetics/'+label)
finally:
    Path(unreal.Paths.project_saved_dir(),'SirisFixValidation.txt').write_text('\n'.join(lines)+f'\nFailures={len(failed)}\n',encoding='utf-8')
if failed: raise RuntimeError(str(failed))
