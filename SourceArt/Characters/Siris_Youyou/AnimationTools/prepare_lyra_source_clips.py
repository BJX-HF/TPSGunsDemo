"""Bake reviewed Freefin clips with Lyra event/IK and rifle grip adaptations.

UE5.8.2 unattended commandlet: -SirisPreparation=<absolute JSON>.
Source imports and original Lyra clips are immutable. New assets only.
Root velocity must come from measured stance-foot motion, never guessed speed.
"""
import importlib.util
import hashlib
import gc
import json
import math
from pathlib import Path
import unreal

spec = importlib.util.spec_from_file_location("siris_deploy", Path(__file__).with_name("deploy_snowbreak_animation_layers.py"))
deploy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(deploy)
api = unreal.AnimationLibrary
def finish():
    unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
PROJECT = Path(unreal.Paths.project_dir()).resolve()
OUT = PROJECT / "Saved/SirisYouyouAnimation"
PREPARED = "/Game/Characters/Siris_Youyou/Animations/SnowbreakPrepared/"
prior_results = {}


def vec(v):
    return [float(v.x), float(v.y), float(v.z)]


def quat(q):
    return [float(q.x), float(q.y), float(q.z), float(q.w)]


def qmul(a, b):
    x,y,z,w = a
    X,Y,Z,W = b
    return [w*X+x*W+y*Z-z*Y, w*Y-x*Z+y*W+z*X,
            w*Z+x*Y-y*X+z*W, w*W-x*X-y*Y-z*Z]


def rotate(q, v):
    return qmul(qmul(q, v + [0.0]), [-q[0],-q[1],-q[2],q[3]])[:3]


def compose(local, parent):
    p,q,s = local
    P,Q,S = parent
    moved = rotate(Q, [p[i]*S[i] for i in range(3)])
    return ([P[i]+moved[i] for i in range(3)], qmul(Q,q), [s[i]*S[i] for i in range(3)])


def relative(world, parent):
    p,q,s = world
    P,Q,S = parent
    inv = [-Q[0],-Q[1],-Q[2],Q[3]]
    moved = rotate(inv,[p[i]-P[i] for i in range(3)])
    return ([moved[i]/S[i] for i in range(3)], qmul(inv,q), [s[i]/S[i] for i in range(3)])


def numeric(t):
    return (vec(t.translation), quat(t.rotation), vec(t.scale3d))


def worlds(local, names, parents):
    result = {}
    for name in names:
        result[name] = local[name] if parents[name] == "None" else compose(local[name],result[parents[name]])
    return result


def set_keys(controller, bone, keys, existing):
    if bone.lower() not in existing:
        assert controller.add_bone_curve(bone, False)
    if not controller.set_bone_track_keys(bone,
            [unreal.Vector(*x[0]) for x in keys], [unreal.Quat(*x[1]) for x in keys],
            [unreal.Vector(*x[2]) for x in keys], False):
        raise RuntimeError("Could not set bone keys: " + bone)


def add_events(original, target, contacts):
    """Copy notify objects/settings; remap each foot event to measured contact."""
    track = "SirisFootContacts"
    api.add_animation_notify_track(target, track)
    events = list(api.get_animation_notify_events(original))
    templates = {}
    for side, suffix in [("L", "Left"), ("R", "Right")]:
        plant = next(e for e in events if str(e.get_editor_property("notify_name")) == "AN_FootPlant_"+suffix)
        time = api.get_anim_notify_event_trigger_time(plant)
        effect = next((e for e in events if str(e.get_editor_property("notify_name")) == "LyraContextEffects"
            and abs(api.get_anim_notify_event_trigger_time(e)-time) < 0.02), None)
        templates[side] = [plant] + ([effect] if effect else [])
    length = float(target.sequence_length)
    for contact in contacts:
        side, time = contact["side"], float(contact["time_seconds"])
        if side not in templates or not 0 <= time < length:
            raise RuntimeError("Invalid measured foot contact")
        api.add_animation_sync_marker(target, side, float(contact.get("sync_time_seconds",time)), track)
        for event in templates[side]:
            if not api.add_animation_notify_event_from_source(target, time, event, track):
                raise RuntimeError("Notify object duplication failed")
    # UE5.8's experimental FromSource preserves the object/settings but leaves
    # NotifyName=None. Restore the original event names explicitly.
    if not unreal.LyraSirisAnimationEditorLibrary.restore_notify_names_from_source(target,original):
        raise RuntimeError("Cannot restore copied notify names")


def prepare(entry, mesh, names, parents):
    source = deploy.load(entry["source"], unreal.AnimSequence)
    original = deploy.load(entry["replace"], unreal.AnimSequence)
    name = original.get_name().replace("MM_", "SF_", 1)
    path = PREPARED + name
    before = {str(deploy.asset_file(deploy.package(x))): deploy.sha256(deploy.asset_file(deploy.package(x))) for x in [source,original]}
    fingerprint = hashlib.sha256(json.dumps({"adapter_version":4,"entry":entry,"inputs":before},sort_keys=True).encode()).hexdigest()
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        owned = prior_results.get(path)
        if owned and owned.get("input_fingerprint") == fingerprint and owned["sha256"] == deploy.sha256(deploy.asset_file(path)):
            return owned, owned["mapping"]
        raise RuntimeError("Prepared output is not an unchanged owned result; refusing overwrite: " + path)
    target = deploy.duplicate(source,path)
    finish()
    length = float(source.sequence_length)
    source_count = int(api.get_num_keys(source))
    if source_count < 2:
        raise RuntimeError("Source needs two or more keys")
    # Component-space helper interpolation must follow the curved FK endpoint
    # between original keys. Dense baking bounds this error in fast foot swings.
    bake_rate = 120 if entry["role"] == "cycle" else 60 if "IdleBreak" in original.get_name() else 30
    count = max(source_count,round(length*bake_rate)+1)
    upper = []
    for name in names:
        current = name
        while current != "None":
            if current == "spine_01":
                upper.append(name)
                break
            current = parents[current]
    rifle = entry.get("rifle_upper_body", False)
    template_path = "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/MM_Rifle_Idle_" + ("ADS" if "ADS" in original.get_name() else "Hipfire")
    template = deploy.load(template_path, unreal.AnimSequence) if rifle else None
    velocity = entry.get("root_velocity_cm_s", [0,0,0])
    if any(velocity) and not entry.get("root_velocity_evidence"):
        raise RuntimeError("Reconstructed root motion requires measurement evidence")
    if entry["role"] == "cycle" and not 25 < math.dist(velocity,[0,0,0]) < 1000:
        raise RuntimeError("Locomotion needs plausible measured root velocity for stride warping")
    tracks = {name: [] for name in names}
    max_grip_error = 0.0
    max_native_lower_error = 0.0
    hand_pairs = [("ik_hand_gun","hand_r"),("ik_hand_l","hand_l"),("ik_hand_r","hand_r")]
    foot_pairs = [("ik_foot_l","foot_l"),("ik_foot_r","foot_r")]
    for frame in range(count):
        time = length*frame/(count-1)
        local = dict(zip(names, [numeric(t) for t in api.get_bone_poses_for_time(source,names,time,False,mesh)]))
        lower_before = {b: local[b] for b in ["pelvis","thigh_l","calf_l","foot_l","thigh_r","calf_r","foot_r"]}
        if rifle:
            # Periodic ease-in/out sampling guarantees equal pose and zero
            # template-time velocity at the loop boundary, even for short clips.
            reference_time = 0.5*(1-math.cos(2*math.pi*time/length))*min(length,float(template.sequence_length))
            original_locals = dict(zip(names,[numeric(t) for t in api.get_bone_poses_for_time(template,names,reference_time,False,mesh)]))
            for bone in upper:
                local[bone] = original_locals[bone]
        p,q,s = local["root"]
        local["root"] = ([p[i]+velocity[i]*time for i in range(3)],q,s)
        world = worlds(local,names,parents)
        for helper, actual in foot_pairs + hand_pairs:
            local[helper] = relative(world[actual],world[parents[helper]])
            world[helper] = world[actual]
        if rifle:
            template_world = worlds(original_locals,names,parents)
            grip_now = relative(world["hand_l"],world["hand_r"])
            grip_before = relative(template_world["hand_l"],template_world["hand_r"])
            max_grip_error = max(max_grip_error, math.dist(grip_now[0],grip_before[0]))
            if abs(abs(sum(a*b for a,b in zip(grip_now[1],grip_before[1])))-1) > 1e-4:
                raise RuntimeError("Rifle relative hand rotation changed")
        for bone, before_pose in lower_before.items():
            max_native_lower_error = max(max_native_lower_error, math.dist(local[bone][0],before_pose[0]))
            if abs(abs(sum(a*b for a,b in zip(local[bone][1],before_pose[1])))-1) > 1e-4:
                raise RuntimeError("Native lower-body rotation changed")
        for bone in names:
            if not all(math.isfinite(v) for values in local[bone] for v in values):
                raise RuntimeError("Nonfinite baked pose")
            tracks[bone].append(local[bone])
    if max_grip_error > 0.001 or max_native_lower_error > 0.001:
        raise RuntimeError("Grip/lower-body preservation failed")
    controller = target.get_editor_property("controller")
    existing = set(str(x).lower() for x in api.get_animation_track_names(target))
    controller.open_bracket("Adapt Freefin to Lyra", False)
    try:
        controller.set_frame_rate(unreal.FrameRate(bake_rate,1),False)
        controller.set_number_of_frames(unreal.FrameNumber(count-1),False)
        for bone in names:
            set_keys(controller,bone,tracks[bone],existing)
    finally:
        controller.close_bracket(False)
    finish()
    api.set_root_motion_enabled(target,api.is_root_motion_enabled(original))
    api.set_root_motion_lock_type(target,api.get_root_motion_lock_type(original))
    if entry["role"] == "cycle":
        # The shared Base AnimBP uses MontagesOnly. Keep the mesh root at its
        # reference pose even if a consumer does not extract sequence root motion.
        # The original root track remains available for motion/stride attributes.
        api.set_is_root_motion_lock_forced(target,True)
        api.set_root_motion_enabled(target,True)
        add_events(original,target,entry["contacts"])
    expected_curves = set(str(x) for x in api.get_animation_curve_names(original,unreal.RawCurveTrackTypes.RCT_FLOAT))
    if expected_curves - {"DisableLegIK"}:
        raise RuntimeError("Unsupported curve adaptation: " + str(expected_curves))
    if "DisableLegIK" in expected_curves:
        # Only sustained aerial loop roles are accepted here: disable ground IK throughout.
        if entry.get("aerial_loop") is not True:
            raise RuntimeError("Jump transition needs a separate contact-aware IK curve")
        api.add_curve(target,"DisableLegIK",unreal.RawCurveTrackTypes.RCT_FLOAT,False)
        api.add_float_curve_keys(target,"DisableLegIK",[0.0,length],[1.0,1.0])
    finish()
    assert unreal.EditorAssetLibrary.save_loaded_asset(target,False)
    finish()
    if any(deploy.sha256(Path(f)) != sha for f,sha in before.items()):
        raise RuntimeError("Source assets were modified")
    details = {"source": entry["source"],"prepared":path,"replace":entry["replace"],
        "native_lower_body_max_position_error_cm":max_native_lower_error,
        "rifle_relative_hands_max_position_error_cm":max_grip_error if rifle else None,
        "rifle_template": template_path if rifle else None,"key_count":count,"length":length,
        "bake_rate_hz":bake_rate,"original_key_count":source_count,
        "rifle_template_time_mode":"cosine_roundtrip" if rifle else None,
        "rifle_template_time_span":min(length,float(template.sequence_length)) if rifle else None,
        "root_velocity_cm_s":velocity,"contacts":entry.get("contacts",[]),
        "force_root_lock":bool(api.is_root_motion_lock_forced(target)),
        "ik_helpers_baked": [x[0] for x in hand_pairs+foot_pairs],
        "semantics":deploy.clip_semantics(target),"sha256":deploy.sha256(deploy.asset_file(path))}
    mapping = {"replace":entry["replace"],"source":path,
        "destination":deploy.DESTINATION_ANIMS + original.get_name().replace("MM_","SF_",1),
        "original_game_asset":entry["original_game_asset"],"source_file":entry["source_file"],
        "source_file_sha256":entry["source_file_sha256"],
        "semantic_review":{"role":entry["role"],"reviewed":True,"source_weapon":"pistol",
            "evidence":entry["evidence"],"timing_and_markers_reviewed":True,
            "root_motion_adaptation":"Cycles expose inferred velocity to the root-motion provider, with forced output-root locking under MontagesOnly." if entry["role"] == "cycle" else None,
            "rifle_pose_fit_evidence":("Preserved Lyra rifle spine_01 subtree; baked hand IK from actual hand transforms. Relative grip error cm="+str(max_grip_error)) if rifle else None}}
    details["input_fingerprint"] = fingerprint
    details["mapping"] = mapping
    return details,mapping


def main():
    global prior_results
    if not unreal.SystemLibrary.get_engine_version().startswith("5.8.2-56702186"):
        raise RuntimeError("Requires UE 5.8.2")
    _,_,args = unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())
    args = {str(k).lower():str(v) for k,v in args.items()}
    config = json.loads(Path(args["sirispreparation"]).read_text(encoding="utf-8"))
    journal = OUT / "lyra-preparation-report.json"
    if journal.exists():
        old = json.loads(journal.read_text(encoding="utf-8"))
        prior_results = {x["prepared"]:x for x in old.get("clips",[])}
    mesh = deploy.load("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny",unreal.SkeletalMesh)
    mod = unreal.SkeletonModifier()
    assert mod.set_skeletal_mesh(mesh)
    names = [str(x) for x in mod.get_all_bone_names()]
    parents = {n:str(mod.get_parent_name(n)) for n in names}
    report = {"clips":[],"success":False}
    mapping = {"schema_version":1,"character":"Siris-Freefin","mappings":[]}
    try:
        for entry in config["clips"]:
            details,item = prepare(entry,mesh,names,parents)
            report["clips"].append(details)
            mapping["mappings"].append(item)
            prior_results[details["prepared"]] = details
            checkpoint = dict(report, clips=list(prior_results.values()))
            (OUT / "lyra-preparation-report.json").write_text(json.dumps(checkpoint,indent=2,ensure_ascii=False),encoding="utf-8")
        report["success"] = True
        (OUT / "snowbreak-deployment-mapping.json").write_text(json.dumps(mapping,indent=2,ensure_ascii=False),encoding="utf-8")
        finish()
        gc.collect()
        print("SIRIS_LYRA_PREPARATION_OK clips="+str(len(report["clips"])))
    except Exception as exc:
        report["error"] = repr(exc)
        raise
    finally:
        if not report["success"]:
            report["clips"] = list(prior_results.values())
        (OUT / "lyra-preparation-report.json").write_text(json.dumps(report,indent=2,ensure_ascii=False),encoding="utf-8")


if __name__ == "__main__":
    main()
