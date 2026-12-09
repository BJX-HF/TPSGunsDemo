"""Import confirmed girl013b body FBX into isolated assets and bake onto Manny.

Requires -SirisFBXReport=<UEFormat conversion-report.json>
         -SirisSourceManifest=<verified base-animation-manifest.json>
         -SirisIdentityConfirmed=girl013b
Only new SnowbreakSource / SnowbreakManny assets are created. Existing assets
are reused only when recorded by this script with an identical file hash.
"""
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import re
import unreal

spec = importlib.util.spec_from_file_location("snowbreak_import_deploy", Path(__file__).with_name("deploy_snowbreak_animation_layers.py"))
helper = importlib.util.module_from_spec(spec)
spec.loader.exec_module(helper)
PROJECT = Path(unreal.Paths.project_dir()).resolve()
OUT = PROJECT / "Saved/SirisYouyouAnimation"
BASE = "/Game/Characters/Siris_Youyou/Animations"
SOURCE = BASE + "/SnowbreakSource"
TARGET = BASE + "/SnowbreakManny/ContactV2"
MESH_PATH = SOURCE + "/Mesh/SK_Snowbreak_Freefin"
SOURCE_RIG = SOURCE + "/Rig/IKR_Snowbreak_Freefin"
TARGET_RIG = SOURCE + "/Rig/IKR_Manny_SnowbreakTarget"
RETARGETER = SOURCE + "/Rig/RTG_Freefin_To_Manny_ContactV2"
JOURNAL = OUT / "source-import-journal.json"
state = json.loads(JOURNAL.read_text(encoding="utf-8")) if JOURNAL.exists() else {"schema_version": 1, "character": "girl013b", "assets": {}}
if state.get("character") != "girl013b":
    raise RuntimeError("Wrong source import journal identity")


def finish_compilation():
    unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()


def record():
    OUT.mkdir(parents=True, exist_ok=True)
    JOURNAL.write_text(json.dumps(state, ensure_ascii=False, indent=2), encoding="utf-8")


def save(asset, input_identity):
    if not helper.package(asset).startswith((SOURCE + "/", TARGET + "/")):
        raise RuntimeError("Attempted save outside isolated source/target directories")
    finish_compilation()
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError("Failed to save " + asset.get_path_name())
    filename = helper.asset_file(helper.package(asset))
    state["assets"][helper.package(asset)] = {"input_identity": input_identity, "sha256": helper.sha256(filename)}
    finish_compilation()
    record()
    return asset


def existing(path, cls, identity):
    if not unreal.EditorAssetLibrary.does_asset_exist(path) and not helper.asset_file(path).exists():
        return None
    entry = state["assets"].get(path)
    if not entry or entry["input_identity"] != identity or helper.sha256(helper.asset_file(path)) != entry["sha256"]:
        raise RuntimeError("Existing asset is not an unchanged owned output; refusing overwrite: " + path)
    return helper.load(path, cls)


def import_task(filename, destination, ui):
    task = unreal.AssetImportTask()
    folder, name = destination.rsplit("/", 1)
    task.set_editor_properties(dict(filename=str(filename), destination_path=folder,
        destination_name=name, replace_existing=False, automated=True, save=False,
        options=ui, factory=unreal.FbxFactory()))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finish_compilation()
    paths = list(task.get_editor_property("imported_object_paths"))
    if not paths:
        raise RuntimeError("FBX import produced no assets: " + str(filename))
    return unreal.load_asset(destination)


def modifier(mesh):
    result = unreal.SkeletonModifier()
    if not result.set_skeletal_mesh(mesh):
        raise RuntimeError("Cannot inspect source reference skeleton")
    return result


def bone_lookup(mesh):
    mod = modifier(mesh)
    names = [str(x) for x in mod.get_all_bone_names()]
    canonical = {}
    for name in names:
        key = re.sub(r"[^a-z0-9]", "", name.lower())
        if key in canonical:
            raise RuntimeError("Ambiguous canonical bone names: " + name)
        canonical[key] = name
    def find(name):
        key = re.sub(r"[^a-z0-9]", "", name.lower())
        if key not in canonical:
            raise RuntimeError("Missing required source bone: " + name)
        return canonical[key]
    return mod, names, find


def chains_for(find, native):
    if native:
        definitions = [("Root", "root_01", "root_01"), ("Spine", "Bip001-Spine", "Bip001-Spine2"),
            ("Neck", "Bip001-Neck", "Bip001-Neck"), ("Head", "Bip001-Head", "Bip001-Head")]
        for side, letter in [("Left", "L"), ("Right", "R")]:
            prefix = "Bip001-" + letter + "-"
            definitions += [(side + "Leg", prefix + "Thigh", prefix + "Foot"),
                (side + "Toe", prefix + "Toe0", prefix + "Toe0"),
                (side + "Clavicle", prefix + "Clavicle", prefix + "Clavicle"),
                (side + "Arm", prefix + "UpperArm", prefix + "Hand")]
            for i, finger in enumerate(["Thumb", "Index", "Middle", "Ring", "Pinky"]):
                definitions.append((side + finger, prefix + "Finger" + str(i), prefix + "Finger" + str(i) + "2"))
    else:
        definitions = [("Root", "root", "root"), ("Spine", "spine_01", "spine_05"),
            ("Neck", "neck_01", "neck_02"), ("Head", "head", "head")]
        for side, letter in [("Left", "l"), ("Right", "r")]:
            definitions += [(side + "Leg", "thigh_" + letter, "foot_" + letter),
                (side + "Toe", "ball_" + letter, "ball_" + letter),
                (side + "Clavicle", "clavicle_" + letter, "clavicle_" + letter),
                (side + "Arm", "upperarm_" + letter, "hand_" + letter)]
            for finger in ["Thumb", "Index", "Middle", "Ring", "Pinky"]:
                definitions.append((side + finger, finger.lower() + "_01_" + letter, finger.lower() + "_03_" + letter))
    return [(name, find(start), find(end)) for name, start, end in definitions]


def create_rig(path, mesh, native):
    mod, names, find = bone_lookup(mesh)
    definitions = chains_for(find, native)
    identity = "biped22_v1:" + helper.package(mesh)
    rig = existing(path, unreal.IKRigDefinition, identity)
    if rig:
        return rig
    folder, name = path.rsplit("/", 1)
    rig = unreal.IKRigDefinitionFactory.create_new_ik_rig_asset(folder, name)
    controller = unreal.IKRigController.get_controller(rig)
    controller.set_skeletal_mesh(mesh)
    assert controller.set_retarget_root(find("Bip001-Pelvis" if native else "pelvis"))
    for chain, start, end in definitions:
        goal = ""
        if not native and chain in {"LeftLeg", "RightLeg", "LeftArm", "RightArm"}:
            goal = chain.replace("Leg", "FootIK").replace("Arm", "HandIK")
            controller.add_new_goal(goal, end)
            index = controller.add_solver("/Script/IKRig.IKRigLimbSolver")
            assert index >= 0 and controller.connect_goal_to_solver(goal, index)
            solver_start = find("clavicle_" + ("l" if chain.startswith("Left") else "r")) if "Arm" in chain else start
            assert controller.set_start_bone(solver_start, index)
            solver = controller.get_solver_controller(index)
            settings = solver.get_solver_settings()
            settings.set_editor_property("max_iterations", 32)
            solver.set_solver_settings(settings)
        assert str(controller.add_retarget_chain(chain, start, end, goal)) == chain
    return save(rig, identity)


def pose_translation(sequence, bone, time):
    pose = unreal.AnimationLibrary.get_bone_pose_for_time(sequence, bone, time, False)
    values = [pose.translation.x, pose.translation.y, pose.translation.z,
              pose.rotation.x, pose.rotation.y, pose.rotation.z, pose.rotation.w,
              pose.scale3d.x, pose.scale3d.y, pose.scale3d.z]
    if not all(math.isfinite(x) for x in values):
        raise RuntimeError("Nonfinite animation pose " + sequence.get_path_name() + " " + bone)
    return pose


def apply_transform(transform, point):
    # FTransform point transform: rotate(scale * point) + translation.
    vx, vy, vz = [point[i] * [transform.scale3d.x, transform.scale3d.y, transform.scale3d.z][i] for i in range(3)]
    qx, qy, qz, qw = transform.rotation.x, transform.rotation.y, transform.rotation.z, transform.rotation.w
    tx, ty, tz = 2 * (qy * vz - qz * vy), 2 * (qz * vx - qx * vz), 2 * (qx * vy - qy * vx)
    return [vx + qw * tx + qy * tz - qz * ty + transform.translation.x,
            vy + qw * ty + qz * tx - qx * tz + transform.translation.y,
            vz + qw * tz + qx * ty - qy * tx + transform.translation.z]


def sample_displacement(sequence, mesh, requested):
    mod = modifier(mesh)
    length = float(sequence.get_editor_property("sequence_length"))
    result = {}
    for bone in requested:
        chain = [bone]
        while str(mod.get_parent_name(chain[-1])) != "None":
            chain.append(str(mod.get_parent_name(chain[-1])))
        positions = []
        for i in range(21):
            point = [0.0, 0.0, 0.0]
            for name in chain:
                point = apply_transform(pose_translation(sequence, name, length * i / 20), point)
            positions.append(point)
        delta = [positions[-1][i] - positions[0][i] for i in range(3)]
        excursions = [math.dist(position, positions[0]) for position in positions]
        result[bone] = {"global_positions_21": positions, "start_to_end_delta_cm": delta,
            "max_excursion_from_first_cm": max(excursions),
            "axis_ranges_cm": [max(x[i] for x in positions) - min(x[i] for x in positions) for i in range(3)]}
    return result


def inverse_transform(transform, point):
    shifted = [point[i] - [transform.translation.x, transform.translation.y, transform.translation.z][i] for i in range(3)]
    inverse_rotation = unreal.Transform()
    inverse_rotation.rotation = unreal.Quat(-transform.rotation.x, -transform.rotation.y, -transform.rotation.z, transform.rotation.w)
    rotated = apply_transform(inverse_rotation, shifted)
    return [rotated[i] / [transform.scale3d.x, transform.scale3d.y, transform.scale3d.z][i] for i in range(3)]


def sample_frames(sequence, mesh, requested):
    mod = modifier(mesh)
    chains = {}
    needed = set()
    for bone in requested:
        chain = [bone]
        while str(mod.get_parent_name(chain[-1])) != "None":
            chain.append(str(mod.get_parent_name(chain[-1])))
        chains[bone] = chain
        needed.update(chain)
    names = sorted(needed)
    count = max(2, int(unreal.AnimationLibrary.get_num_keys(sequence)))
    length = float(sequence.get_editor_property("sequence_length"))
    frames = []
    for frame in range(count):
        time = length * frame / (count - 1)
        poses = unreal.AnimationLibrary.get_bone_poses_for_time(sequence, names, time, False, mesh)
        local = dict(zip(names, poses))
        positions = {}
        for bone, chain in chains.items():
            point = [0.0, 0.0, 0.0]
            for name in chain:
                point = apply_transform(local[name], point)
            if not all(math.isfinite(x) for x in point):
                raise RuntimeError("Nonfinite component pose: " + bone)
            relative = point
            for name in reversed(chains[requested[0]]):
                relative = inverse_transform(local[name], relative)
            positions[bone] = {"component_cm": point, "relative_root_cm": relative}
        frames.append({"frame": frame, "time_seconds": time, "bones": positions})
    summary = {}
    for bone in requested:
        positions = [x["bones"][bone]["component_cm"] for x in frames]
        summary[bone] = {"start_to_end_delta_cm": [positions[-1][i] - positions[0][i] for i in range(3)],
            "max_excursion_from_first_cm": max(math.dist(p, positions[0]) for p in positions),
            "axis_ranges_cm": [max(p[i] for p in positions) - min(p[i] for p in positions) for i in range(3)]}
    return {"asset": helper.package(sequence), "root_bone": requested[0], "sampled_key_count": count,
            "duration_seconds": length, "frames": frames, "summary": summary}


def main():
    if not unreal.SystemLibrary.get_engine_version().startswith("5.8.2-56702186"):
        raise RuntimeError("Requires UE 5.8.2-56702186")
    _, _, params = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    args = {str(k).lower(): str(v) for k, v in params.items()}
    if args.get("sirisidentityconfirmed") != "girl013b":
        raise ValueError("Requires explicit confirmed target girl013b; old probes are prohibited")
    conversion_path = Path(args["sirisfbxreport"]).resolve(strict=True)
    metadata_path = Path(args["sirissourcemanifest"]).resolve(strict=True)
    conversion = json.loads(conversion_path.read_text(encoding="utf-8"))
    metadata = json.loads(metadata_path.read_text(encoding="utf-8"))
    if Path(conversion["source_model"]).name != "girl013b_body01_skm.uemodel":
        raise ValueError("Only the confirmed girl013b combat body model is accepted")
    if not conversion.get("clips"):
        raise ValueError("No target FBX clips in conversion report")
    originals = {x["name"]: x for x in metadata["animations"]}
    clips = []
    for clip in conversion["clips"]:
        filename = Path(clip["fbx"]).resolve(strict=True)
        native_name = Path(clip["source"]).stem
        original = originals[native_name]
        skeleton_id = original["skeleton"]["ObjectPath"]
        if "/girl013b_body01_skm_Skeleton." not in skeleton_id or "RealAnimationProbe" in str(filename):
            raise ValueError("Wrong body skeleton or prohibited probe clip: " + native_name)
        if clip.get("excluded_tracks"):
            raise ValueError("Target FBX report contains excluded tracks; requires explicit import review")
        source_file = Path(clip["source"]).resolve(strict=True)
        original_export = next(x for x in original["exports"] if Path(x["path"]).resolve() == source_file)
        if helper.sha256(source_file) != original_export["sha256"]:
            raise RuntimeError("Native UEAnim export changed after metadata audit")
        clips.append({"fbx": filename, "sha256": helper.sha256(filename), "name": "SB_" + native_name,
                      "conversion": clip, "original": original})
    names = [x["name"] for x in clips]
    if len(names) != len(set(names)):
        raise ValueError("Duplicate source animation names")
    protected = ["/Game/Characters/Heroes/Mannequin/Meshes/SK_Mannequin",
                 "/Game/Characters/Heroes/Mannequin/Rig/IK_Mannequin",
                 "/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_Skeleton",
                 "/Game/Characters/Siris_Youyou/Animations/RTG_Siris_Youyou"]
    before = {x: helper.sha256(helper.asset_file(x)) for x in protected}
    source_model_sha = helper.sha256(Path(conversion["source_model"]).resolve(strict=True))
    if state.get("source_model_sha256") and state["source_model_sha256"] != source_model_sha:
        raise RuntimeError("Source model changed between conversion batches")
    state["source_model_sha256"] = source_model_sha
    mesh_identity = state["assets"].get(MESH_PATH, {}).get("input_identity", clips[0]["sha256"])
    mesh = existing(MESH_PATH, unreal.SkeletalMesh, mesh_identity)
    if not mesh:
        ui = unreal.FbxImportUI()
        ui.set_editor_properties(dict(import_mesh=True, import_as_skeletal=True, import_animations=False,
            create_physics_asset=False, import_materials=False, import_textures=False,
            automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH))
        data = ui.get_editor_property("skeletal_mesh_import_data")
        data.set_editor_properties(dict(update_skeleton_reference_pose=False, use_t0_as_ref_pose=False,
            import_morph_targets=False, import_uniform_scale=1.0, convert_scene=True, convert_scene_unit=True))
        mesh = import_task(clips[0]["fbx"], MESH_PATH, ui)
        if not isinstance(mesh, unreal.SkeletalMesh):
            raise RuntimeError("Target native model import failed")
        save(mesh.get_editor_property("skeleton"), mesh_identity)
        save(mesh, mesh_identity)
    source_skeleton = mesh.get_editor_property("skeleton")
    mod, source_names, find_source = bone_lookup(mesh)
    root = find_source("root_01")
    pelvis = find_source("Bip001-Pelvis")
    pelvis_reference = mod.get_bone_transform(pelvis, True)
    root_reference = mod.get_bone_transform(root, False)
    if not 50 < pelvis_reference.translation.z < 150 or any(abs(x - 1) > 0.01 for x in [root_reference.scale3d.x, root_reference.scale3d.y, root_reference.scale3d.z]):
        raise RuntimeError("Imported native reference pose has wrong units/orientation/root scale")
    imported = []
    report = {"engine": unreal.SystemLibrary.get_engine_version(), "source_model": helper.package(mesh),
        "source_skeleton": source_skeleton.get_path_name(), "source_bone_count": len(source_names),
        "pelvis_reference_global_cm": str(pelvis_reference), "conversion_report": str(conversion_path), "clips": []}
    for clip in clips:
        destination = SOURCE + "/Animations/" + clip["name"]
        sequence = existing(destination, unreal.AnimSequence, clip["sha256"])
        if not sequence:
            ui = unreal.FbxImportUI()
            ui.set_editor_properties(dict(import_mesh=False, import_as_skeletal=False, import_animations=True,
                skeleton=source_skeleton, import_materials=False, import_textures=False, create_physics_asset=False,
                automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_ANIMATION))
            data = ui.get_editor_property("anim_sequence_import_data")
            data.set_editor_properties(dict(animation_length=unreal.FBXAnimationLengthImportType.FBXALIT_EXPORTED_TIME,
                import_custom_attribute=True, remove_redundant_keys=False, preserve_local_transform=True,
                use_default_sample_rate=False, custom_sample_rate=0, import_uniform_scale=1.0,
                convert_scene=True, convert_scene_unit=True))
            sequence = import_task(clip["fbx"], destination, ui)
            if not isinstance(sequence, unreal.AnimSequence) or sequence.get_editor_property("skeleton") != source_skeleton:
                raise RuntimeError("Animation import failed or changed skeleton: " + destination)
            duration = float(sequence.get_editor_property("sequence_length"))
            expected = float(clip["original"]["sequence_length_seconds"])
            if abs(duration - expected) > 1 / float(clip["conversion"]["fps"]) + 0.002:
                raise RuntimeError("Imported animation duration differs from original: " + destination)
            save(sequence, clip["sha256"])
        imported.append((clip, sequence))
    # Native skeleton is new and isolated; curve registration may have dirtied it.
    save(source_skeleton, mesh_identity)
    native_rig = create_rig(SOURCE_RIG, mesh, True)
    manny = helper.load("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny", unreal.SkeletalMesh)
    target_rig = create_rig(TARGET_RIG, manny, False)
    identity = "biped22_source_foot_contacts_v2"
    retargeter = existing(RETARGETER, unreal.IKRetargeter, identity)
    if not retargeter:
        folder, name = RETARGETER.rsplit("/", 1)
        retargeter = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.IKRetargeter, unreal.IKRetargetFactory())
        rc = unreal.IKRetargeterController.get_controller(retargeter)
        rc.set_ik_rig(unreal.RetargetSourceOrTarget.SOURCE, native_rig)
        rc.set_ik_rig(unreal.RetargetSourceOrTarget.TARGET, target_rig)
        rc.set_preview_mesh(unreal.RetargetSourceOrTarget.SOURCE, mesh)
        rc.set_preview_mesh(unreal.RetargetSourceOrTarget.TARGET, manny)
        rc.remove_all_ops()
        rc.add_default_ops()
        for chain in unreal.IKRigController.get_controller(target_rig).get_retarget_chains():
            assert rc.set_source_chain(chain.chain_name, chain.chain_name)
        for i in range(rc.get_num_retarget_ops()):
            controller = rc.get_op_controller(i)
            if isinstance(controller, unreal.IKRetargetPelvisMotionController):
                controller.set_source_pelvis_bone(pelvis)
                controller.set_target_pelvis_bone("pelvis")
            if isinstance(controller, unreal.IKRetargetRootMotionController):
                controller.set_source_root_bone(root)
                controller.set_target_root_bone("root")
                controller.set_target_pelvis_bone("pelvis")
        rc.auto_align_all_bones(unreal.RetargetSourceOrTarget.SOURCE)
        # Match the original foot trajectories explicitly, with uniform body
        # height scaling and the target mannequin's authored ankle clearance.
        # This avoids asymmetric FK limb-length error in fast native strides.
        source_mod, _, source_find = bone_lookup(mesh)
        target_mod, _, target_find = bone_lookup(manny)
        height_ratio = target_mod.get_bone_transform(target_find("pelvis"), True).translation.z / source_mod.get_bone_transform(pelvis, True).translation.z
        source_ankle_z = sum(source_mod.get_bone_transform(source_find("Bip001-" + side + "-Foot"), True).translation.z for side in ["L", "R"]) / 2
        target_ankle_z = sum(target_mod.get_bone_transform(target_find("foot_" + side), True).translation.z for side in ["l", "r"]) / 2
        ankle_offset = target_ankle_z - source_ankle_z * height_ratio
        run_name = next(rc.get_op_name(i) for i in range(rc.get_num_retarget_ops()) if isinstance(rc.get_op_controller(i), unreal.IKRetargetRunIKRigController))
        index = rc.add_retarget_op("/Script/IKRig.IKRetargetBlendToSourceOp")
        name = rc.get_op_name(index)
        rc.set_parent_op_by_name(name, run_name)
        controller = rc.get_op_controller(rc.get_index_of_op_by_name(name))
        settings = controller.get_settings()
        entries = []
        for chain_name in ["LeftLeg", "RightLeg"]:
            entry = unreal.IKRetargetBlendToSourceChainSettings()
            entry.target_chain_name = chain_name
            entry.blend_to_source = 1.0
            entry.rotation_alpha = 0.0
            entries.append(entry)
        settings.chains = entries
        controller.set_settings(settings)
        index = rc.add_retarget_op("/Script/IKRig.IKRetargetScaleGoalsOp")
        name = rc.get_op_name(index)
        rc.set_parent_op_by_name(name, run_name)
        controller = rc.get_op_controller(rc.get_index_of_op_by_name(name))
        settings = controller.get_settings()
        entries = []
        for chain_name in ["LeftLeg", "RightLeg"]:
            entry = unreal.IKRetargetScaleGoalsChainSettings()
            entry.target_chain_name = chain_name
            entry.scale_horizontal = height_ratio
            entry.scale_vertical = height_ratio
            entries.append(entry)
        settings.chains = entries
        controller.set_settings(settings)
        index = rc.add_retarget_op("/Script/IKRig.IKRetargetOffsetGoalsOp")
        name = rc.get_op_name(index)
        rc.set_parent_op_by_name(name, run_name)
        controller = rc.get_op_controller(rc.get_index_of_op_by_name(name))
        settings = controller.get_settings()
        entries = []
        for chain_name in ["LeftLeg", "RightLeg"]:
            entry = unreal.IKRetargetOffsetGoalsChainSettings()
            entry.target_chain_name = chain_name
            entry.global_translation_offset = unreal.Vector(0, 0, ankle_offset)
            entries.append(entry)
        settings.chains = entries
        controller.set_settings(settings)
        report["foot_contact_setup"] = {"height_ratio": height_ratio, "global_ankle_z_offset_cm": ankle_offset,
            "source_reference_ankle_z_cm": source_ankle_z, "target_reference_ankle_z_cm": target_ankle_z}
        save(retargeter, identity)
    pending = []
    for clip, sequence in imported:
        destination = TARGET + "/" + clip["name"] + "_Manny"
        if not existing(destination, unreal.AnimSequence, clip["sha256"]):
            pending.append(unreal.EditorAssetLibrary.find_asset_data(helper.package(sequence)))
    if pending:
        inputs = unreal.IKRetargetBatchOperationInputs()
        inputs.set_editor_properties(dict(assets_to_retarget=pending, source_mesh=mesh, target_mesh=manny,
            ik_retarget_asset=retargeter, target_path=TARGET, suffix="_Manny", overwrite_existing_files=False,
            include_referenced_assets=False))
        outputs = unreal.IKRetargetBatchOperation.run_batch_retarget(inputs)
        finish_compilation()
        if len(outputs) != len(pending):
            raise RuntimeError("Batch retarget returned an unexpected asset count")
        identities = {clip["name"] + "_Manny": clip["sha256"] for clip, _ in imported}
        for data in outputs:
            target = data.get_asset()
            if target.get_editor_property("skeleton") != manny.get_editor_property("skeleton"):
                raise RuntimeError("Retargeted sequence is not on Manny Skeleton")
            save(target, identities[target.get_name()])
    finish_compilation()
    _, _, find_target = bone_lookup(manny)
    runtime_paths = []
    for clip, sequence in imported:
        target_path = TARGET + "/" + clip["name"] + "_Manny"
        target = helper.load(target_path, unreal.AnimSequence)
        native_samples = sample_frames(sequence, mesh, [root, find_source("Bip001"), pelvis,
            find_source("Bip001-L-Foot"), find_source("Bip001-R-Foot")])
        manny_samples = sample_frames(target, manny, [find_target("root"), find_target("pelvis"),
            find_target("hand_l"), find_target("hand_r"), find_target("foot_l"), find_target("foot_r")])
        sample_path = OUT / "PoseSamples" / (clip["name"] + ".json")
        sample_path.parent.mkdir(parents=True, exist_ok=True)
        sample_path.write_text(json.dumps({"native": native_samples, "manny": manny_samples}, ensure_ascii=False, indent=2), encoding="utf-8")
        report["clips"].append({"original_game_asset": clip["original"]["source_object"],
            "fbx": str(clip["fbx"]), "fbx_sha256": clip["sha256"],
            "source_asset": helper.package(sequence), "manny_asset": target_path,
            "source_semantics": helper.clip_semantics(sequence), "target_semantics": helper.clip_semantics(target),
            "native_global_motion": native_samples["summary"], "manny_global_motion": manny_samples["summary"],
            "frame_pose_samples_json": str(sample_path)})
        runtime_paths.append(target_path)
    report["changed_protected_assets"] = [x for x, digest in before.items() if helper.sha256(helper.asset_file(x)) != digest]
    report["retargeter"] = RETARGETER
    previous_report = OUT / "source-import-retarget-report.json"
    if previous_report.exists():
        previous_clips = [x for x in json.loads(previous_report.read_text(encoding="utf-8")).get("clips", []) if x["manny_asset"].startswith(TARGET + "/")]
        merged = {x["manny_asset"]: x for x in previous_clips}
        merged.update({x["manny_asset"]: x for x in report["clips"]})
        report["clips"] = list(merged.values())
        runtime_paths = list(merged)
    (OUT / "source-import-retarget-report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    (OUT / "snowbreak-manny-runtime-list.txt").write_text("\n".join(runtime_paths) + "\n", encoding="utf-8")
    if report["changed_protected_assets"]:
        raise RuntimeError("Existing source skeleton/rig was unexpectedly modified")
    finish_compilation()
    print("SNOWBREAK_SOURCE_RETARGET_OK clips=" + str(len(report["clips"])))


if __name__ == "__main__":
    main()
