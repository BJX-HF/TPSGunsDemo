"""Isolated UE5.8.2 import-yaw probe for Freefin -> Manny basis normalization.

Run with -run=pythonscript -script=<this file>. No runtime layers are changed.
Creates only QualityReview20261209/BasisSource and BasisManny assets; outputs
reports/samples under Saved/SirisAnimationReview_20261209/BasisProbe.
"""
import gc
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import unreal

PROJECT = Path(unreal.Paths.project_dir()).resolve()
OUT = PROJECT / "Saved/SirisAnimationReview_20261209/BasisProbe"
BASE = "/Game/Characters/Siris_Youyou/Animations/QualityReview20261209"
SOURCE = BASE + "/BasisSource"
TARGET = BASE + "/BasisManny"
MESH = SOURCE + "/Mesh/SK_Freefin_Yaw90"
SOURCE_RIG = SOURCE + "/Rig/IKR_Freefin_Yaw90"
TARGET_RIG = SOURCE + "/Rig/IKR_Manny_BasisProbe"
RETARGETER = SOURCE + "/Rig/RTG_Freefin_Yaw90_To_Manny"
YAW = 90.0
ALL_SUFFIXES = ("base_stand","base_idle01","base_run_loop","shoot_run_f","shoot_run_b","shoot_run_l","shoot_run_r","base_jump_loop","base_fall_loop")

spec = importlib.util.spec_from_file_location("basis_import_helpers", Path(__file__).with_name("import_retarget_snowbreak_source.py"))
imp = importlib.util.module_from_spec(spec)
spec.loader.exec_module(imp)
# Rebind helper ownership/journal before any operation that may save an asset.
# Importing the helper only reads its original journal; none of it is reused.
imp.SOURCE, imp.TARGET, imp.OUT = SOURCE, TARGET, OUT
imp.JOURNAL = OUT / "isolated-import-journal.json"
imp.state = json.loads(imp.JOURNAL.read_text(encoding="utf-8")) if imp.JOURNAL.exists() else {"schema_version": 1, "character": "girl013b", "assets": {}}
helper = imp.helper


def identity(kind, value):
    return json.dumps({"kind": kind, "value": value, "import_yaw": YAW, "version": 1}, sort_keys=True)


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def write_json(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(data, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")


def numeric(t):
    return ([float(t.translation.x), float(t.translation.y), float(t.translation.z)],
            [float(t.rotation.x), float(t.rotation.y), float(t.rotation.z), float(t.rotation.w)],
            [float(t.scale3d.x), float(t.scale3d.y), float(t.scale3d.z)])


def qmul(a, b):
    x,y,z,w = a
    X,Y,Z,W = b
    return [w*X+x*W+y*Z-z*Y, w*Y-x*Z+y*W+z*X, w*Z+x*Y-y*X+z*W, w*W-x*X-y*Y-z*Z]


def compose(local, parent):
    p,q,s = local
    P,Q,S = parent
    v = [p[i]*S[i] for i in range(3)]
    moved = qmul(qmul(Q,v+[0]),[-Q[0],-Q[1],-Q[2],Q[3]])[:3]
    return ([P[i]+moved[i] for i in range(3)],qmul(Q,q),[s[i]*S[i] for i in range(3)])


def sample(sequence, mesh, requested, root, feet):
    mod, names, _ = imp.bone_lookup(mesh)
    parents = {name: str(mod.get_parent_name(name)) for name in names}
    length = float(sequence.sequence_length)
    count = round(length*60)+1
    frames = []
    for frame in range(count):
        time = length*frame/(count-1)
        local = dict(zip(names,[numeric(x) for x in unreal.AnimationLibrary.get_bone_poses_for_time(sequence,names,time,False,mesh)]))
        component = {}
        for bone in names:
            component[bone] = local[bone] if parents[bone] == "None" else compose(local[bone],component[parents[bone]])
        records = {}
        for bone in requested:
            p,q,s = component[bone]
            if not all(math.isfinite(v) for values in (p,q,s) for v in values):
                raise RuntimeError("Nonfinite pose: "+bone)
            records[bone] = {"local_position_cm":local[bone][0],"local_quaternion_xyzw":local[bone][1],
                "component_position_cm":p,"component_quaternion_xyzw":q,
                "root_origin_component_axes_cm":[p[i]-component[root][0][i] for i in range(3)]}
        frames.append({"frame":frame,"time_seconds":time,"bones":records})
    summary = {}
    for bone in requested:
        pts = [f["bones"][bone]["component_position_cm"] for f in frames]
        summary[bone] = {"axis_ranges_cm":[max(p[a] for p in pts)-min(p[a] for p in pts) for a in range(3)],
            "start_position_cm":pts[0],"end_position_cm":pts[-1],
            "start_quaternion_xyzw":frames[0]["bones"][bone]["component_quaternion_xyzw"]}
    direction = {}
    # Report component-space foot travel, not root-rotated coordinates: the
    # purpose of this experiment is precisely to establish the common CS basis.
    for foot in feet:
        pts = [f["bones"][foot]["root_origin_component_axes_cm"] for f in frames[:-1]]
        dt = length/len(pts)
        low, high = min(p[2] for p in pts), max(p[2] for p in pts)
        band = min(6,max(2.5,0.25*(high-low)))
        velocities = [[(pts[(i+1)%len(pts)][a]-pts[(i-1)%len(pts)][a])/(2*dt) for a in range(3)] for i in range(len(pts))]
        supporting = [v for p,v in zip(pts,velocities) if p[2]<=low+band and abs(v[2])<=30]
        mean = [-sum(v[a] for v in supporting)/len(supporting) for a in range(2)] if supporting else None
        direction[foot] = {"minimum_ankle_height_cm":low,"support_samples":len(supporting),
            "inferred_support_opposing_velocity_xy_cm_s":mean,
            "component_xy_range_cm":summary[foot]["axis_ranges_cm"][:2]}
    return {"asset":helper.package(sequence),"mesh":helper.package(mesh),"duration_seconds":length,
        "sample_rate_hz":60,"root_bone":root,"frames":frames,"summary":summary,"foot_direction_evidence":direction}


def make_retargeter(mesh, manny):
    source_rig = imp.create_rig(SOURCE_RIG,mesh,True)
    target_rig = imp.create_rig(TARGET_RIG,manny,False)
    ident = identity("retargeter","ContactV2 settings with pre-normalized source basis")
    asset = imp.existing(RETARGETER,unreal.IKRetargeter,ident)
    if asset:
        return asset, {"reused":True}
    folder,name = RETARGETER.rsplit("/",1)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,unreal.IKRetargeter,unreal.IKRetargetFactory())
    rc = unreal.IKRetargeterController.get_controller(asset)
    rc.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE,source_rig)
    rc.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET,target_rig)
    rc.set_preview_mesh(unreal.RetargetSourceOrTarget.SOURCE,mesh)
    rc.set_preview_mesh(unreal.RetargetSourceOrTarget.TARGET,manny)
    rc.remove_all_ops()
    rc.add_default_ops()
    for chain in unreal.IKRigController.get_controller(target_rig).get_retarget_chains():
        assert rc.set_source_chain(chain.chain_name,chain.chain_name)
    sm,_,sf = imp.bone_lookup(mesh)
    tm,_,tf = imp.bone_lookup(manny)
    for index in range(rc.get_num_retarget_ops()):
        controller = rc.get_op_controller(index)
        if isinstance(controller,unreal.IKRetargetPelvisMotionController):
            controller.set_source_pelvis_bone(sf("Bip001-Pelvis"))
            controller.set_target_pelvis_bone("pelvis")
        if isinstance(controller,unreal.IKRetargetRootMotionController):
            controller.set_source_root_bone(sf("root_01"))
            controller.set_target_root_bone("root")
            controller.set_target_pelvis_bone("pelvis")
    rc.auto_align_all_bones(unreal.RetargetSourceOrTarget.SOURCE)
    ratio = tm.get_bone_transform(tf("pelvis"),True).translation.z / sm.get_bone_transform(sf("Bip001-Pelvis"),True).translation.z
    source_z = sum(sm.get_bone_transform(sf("Bip001-"+s+"-Foot"),True).translation.z for s in ("L","R"))/2
    target_z = sum(tm.get_bone_transform(tf("foot_"+s),True).translation.z for s in ("l","r"))/2
    offset = target_z-source_z*ratio
    run_name = next(rc.get_op_name(i) for i in range(rc.get_num_retarget_ops()) if isinstance(rc.get_op_controller(i),unreal.IKRetargetRunIKRigController))
    operations = [
        ("IKRetargetBlendToSourceOp",unreal.IKRetargetBlendToSourceChainSettings,{"blend_to_source":1.0,"rotation_alpha":0.0}),
        ("IKRetargetScaleGoalsOp",unreal.IKRetargetScaleGoalsChainSettings,{"scale_horizontal":ratio,"scale_vertical":ratio}),
        ("IKRetargetOffsetGoalsOp",unreal.IKRetargetOffsetGoalsChainSettings,{"global_translation_offset":unreal.Vector(0,0,offset)})]
    for op,entry_type,values in operations:
        index = rc.add_retarget_op("/Script/IKRig."+op)
        name = rc.get_op_name(index)
        rc.set_parent_op_by_name(name,run_name)
        controller = rc.get_op_controller(rc.get_index_of_op_by_name(name))
        settings = controller.get_settings()
        entries = []
        for chain in ("LeftLeg","RightLeg"):
            entry = entry_type()
            entry.target_chain_name = chain
            for key,value in values.items():
                entry.set_editor_property(key,value)
            entries.append(entry)
        settings.chains = entries
        controller.set_settings(settings)
    imp.save(asset,ident)
    return asset,{"height_ratio":ratio,"ankle_z_offset_cm":offset,"source_ankle_z_cm":source_z,"target_ankle_z_cm":target_z}


def main():
    if not unreal.SystemLibrary.get_engine_version().startswith("5.8.2-56702186"):
        raise RuntimeError("Requires UE5.8.2-56702186")
    OUT.mkdir(parents=True,exist_ok=True)
    _,_,params = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    args = {str(k).lower():str(v) for k,v in params.items()}
    requested = args.get("sirisbasisclips","base_stand,shoot_run_f")
    suffixes = ALL_SUFFIXES if requested.lower()=="all" else tuple(x.strip() for x in requested.split(",") if x.strip())
    if not suffixes or set(suffixes)-set(ALL_SUFFIXES) or len(suffixes)!=len(set(suffixes)):
        raise ValueError("SirisBasisClips must be all or distinct supported suffixes: "+",".join(ALL_SUFFIXES))
    native_names = tuple("girl013b_wp04a_"+suffix for suffix in suffixes)
    saved = PROJECT / "Saved/SirisYouyouAnimation"
    original_report_path = saved / "source-import-retarget-report.json"
    conversion_path = saved / "SirisFreefinFBX/combined-locomotion-conversion-report.json"
    original_report,conversion = read_json(original_report_path),read_json(conversion_path)
    if Path(conversion["source_model"]).name != "girl013b_body01_skm.uemodel":
        raise RuntimeError("Wrong source model identity")
    by_name = {Path(x["fbx"]).stem:x for x in original_report["clips"]}
    conversion_names = {Path(x["fbx"]).stem:x for x in conversion["clips"]}
    clips = [by_name[name] for name in native_names]
    mesh_clip = by_name["girl013b_wp04a_base_stand"]
    protected_files = []
    for folder in ("SnowbreakSource","SnowbreakManny","SnowbreakPrepared","SnowbreakLayers"):
        protected_files.extend((PROJECT / "Content/Characters/Siris_Youyou/Animations" / folder).rglob("*.uasset"))
    protected_files.extend([helper.asset_file("/Game/Characters/Heroes/Mannequin/Meshes/SK_Mannequin"),
        helper.asset_file("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny"),original_report_path,conversion_path])
    for clip in clips+[mesh_clip]:
        filename = Path(clip["fbx"])
        if helper.sha256(filename) != clip["fbx_sha256"]:
            raise RuntimeError("Original FBX changed: "+str(filename))
        if conversion_names[filename.stem].get("excluded_tracks"):
            raise RuntimeError("Source conversion excluded tracks")
        protected_files.append(filename)
    protected_files.append(Path(conversion["source_model"]))
    before = {str(p):helper.sha256(p) for p in protected_files}
    report = {"success":False,"engine":unreal.SystemLibrary.get_engine_version(),"import_rotation_yaw_degrees":YAW,
        "source_model":conversion["source_model"],"source_model_sha256":helper.sha256(Path(conversion["source_model"])),
        "scope":"Isolated source mesh+animations import basis experiment, identical ContactV2 retarget operations; no deployed assets changed.",
        "protected_file_sha256_before":before,"clips":[],"errors":[]}
    try:
        mesh_identity = identity("mesh",mesh_clip["fbx_sha256"])
        mesh = imp.existing(MESH,unreal.SkeletalMesh,mesh_identity)
        if not mesh:
            ui = unreal.FbxImportUI()
            ui.set_editor_properties(dict(import_mesh=True,import_as_skeletal=True,import_animations=False,
                create_physics_asset=False,import_materials=False,import_textures=False,
                automated_import_should_detect_type=False,mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH))
            data = ui.get_editor_property("skeletal_mesh_import_data")
            data.set_editor_properties(dict(update_skeleton_reference_pose=False,use_t0_as_ref_pose=False,
                import_morph_targets=False,import_uniform_scale=1.0,convert_scene=True,convert_scene_unit=True,
                import_rotation=unreal.Rotator(pitch=0,yaw=YAW,roll=0)))
            mesh = imp.import_task(Path(mesh_clip["fbx"]),MESH,ui)
            if not isinstance(mesh,unreal.SkeletalMesh):
                raise RuntimeError("Source mesh import failed")
            imp.save(mesh.get_editor_property("skeleton"),mesh_identity)
            imp.save(mesh,mesh_identity)
        skeleton = mesh.get_editor_property("skeleton")
        report["source_mesh_asset"] = helper.package(mesh)
        report["mesh_import_rotation"] = str(mesh.get_editor_property("asset_import_data").get_editor_property("import_rotation"))
        imported = []
        for clip in clips:
            name = "SB_"+Path(clip["fbx"]).stem
            ident = identity("animation",clip["fbx_sha256"])
            sequence = imp.existing(SOURCE+"/Animations/"+name,unreal.AnimSequence,ident)
            if not sequence:
                ui = unreal.FbxImportUI()
                ui.set_editor_properties(dict(import_mesh=False,import_as_skeletal=False,import_animations=True,
                    skeleton=skeleton,import_materials=False,import_textures=False,create_physics_asset=False,
                    automated_import_should_detect_type=False,mesh_type_to_import=unreal.FBXImportType.FBXIT_ANIMATION))
                data = ui.get_editor_property("anim_sequence_import_data")
                data.set_editor_properties(dict(animation_length=unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME,
                    import_custom_attribute=True,remove_redundant_keys=False,preserve_local_transform=True,
                    use_default_sample_rate=False,custom_sample_rate=0,import_uniform_scale=1.0,
                    convert_scene=True,convert_scene_unit=True,import_rotation=unreal.Rotator(pitch=0,yaw=YAW,roll=0)))
                sequence = imp.import_task(Path(clip["fbx"]),SOURCE+"/Animations/"+name,ui)
                if not isinstance(sequence,unreal.AnimSequence) or sequence.get_editor_property("skeleton") != skeleton:
                    raise RuntimeError("Animation import failed")
                if abs(float(sequence.sequence_length)-clip["source_semantics"]["length"]) > 0.035:
                    raise RuntimeError("Unexpected animation duration")
                imp.save(sequence,ident)
            imported.append((clip,sequence,ident))
        imp.save(skeleton,mesh_identity)
        manny = helper.load("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny",unreal.SkeletalMesh)
        retargeter,setup = make_retargeter(mesh,manny)
        report["retargeter"],report["foot_contact_setup"] = RETARGETER,setup
        pending = [unreal.EditorAssetLibrary.find_asset_data(helper.package(seq)) for clip,seq,ident in imported
                   if not imp.existing(TARGET+"/"+seq.get_name()+"_Manny",unreal.AnimSequence,ident)]
        if pending:
            inputs = unreal.IKRetargetBatchOperationInputs()
            inputs.set_editor_properties(dict(assets_to_retarget=pending,source_mesh=mesh,target_mesh=manny,
                ik_retarget_asset=retargeter,target_path=TARGET,suffix="_Manny",overwrite_existing_files=False,include_referenced_assets=False))
            outputs = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
            imp.finish_compilation()
            if len(outputs)!=len(pending):
                raise RuntimeError("Unexpected retarget output count")
            identities = {seq.get_name()+"_Manny":ident for _,seq,ident in imported}
            for data in outputs:
                target = data.get_asset()
                if target.get_editor_property("skeleton") != manny.get_editor_property("skeleton"):
                    raise RuntimeError("Retarget result uses wrong skeleton")
                imp.save(target,identities[target.get_name()])
        _,source_bones,sf = imp.bone_lookup(mesh)
        _,_,tf = imp.bone_lookup(manny)
        report["source_bone_count"] = len(source_bones)
        for clip,sequence,ident in imported:
            target = helper.load(TARGET+"/"+sequence.get_name()+"_Manny",unreal.AnimSequence)
            native = sample(sequence,mesh,[sf(x) for x in ("root_01","Bip001","Bip001-Pelvis","Bip001-L-Foot","Bip001-R-Foot")],sf("root_01"),[sf("Bip001-L-Foot"),sf("Bip001-R-Foot")])
            result = sample(target,manny,[tf(x) for x in ("root","pelvis","spine_03","hand_l","hand_r","foot_l","foot_r")],tf("root"),[tf("foot_l"),tf("foot_r")])
            path = OUT / (sequence.get_name()+".json")
            write_json(path,{"native":native,"manny":result})
            report["clips"].append({"original_game_asset":clip["original_game_asset"],"fbx":clip["fbx"],"fbx_sha256":clip["fbx_sha256"],
                "source_asset":helper.package(sequence),"target_asset":helper.package(target),"pose_samples":str(path),
                "animation_import_rotation":str(sequence.get_editor_property("asset_import_data").get_editor_property("import_rotation")),
                "source_summary":native["summary"],"target_summary":result["summary"],
                "target_direction_evidence":result["foot_direction_evidence"],
                "original_contact_v2_summary":clip["manny_global_motion"]})
        imp.finish_compilation()
        report["changed_protected_files"] = [p for p,digest in before.items() if helper.sha256(Path(p))!=digest]
        if report["changed_protected_files"]:
            raise RuntimeError("Existing assets or inputs changed")
        report["success"] = True
        print("SIRIS_BASIS_PROBE_OK clips="+str(len(report["clips"])))
    except Exception as exc:
        report["errors"].append(repr(exc))
        raise
    finally:
        write_json(OUT/"basis-probe-report.json",report)
        imp.finish_compilation()
        gc.collect()


if __name__ == "__main__":
    main()
