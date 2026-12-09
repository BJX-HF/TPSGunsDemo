"""Create isolated V3 Lyra candidates with bounded rifle-right support strength.

Run only as an unattended nullrhi Python commandlet. Never changes runtime layer
selection or existing assets. Requires a successful full BasisProbe report.
Existing owned, unchanged outputs are reused; unknown/changed outputs are rejected.
"""
import gc
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import unreal

SPEC = importlib.util.spec_from_file_location("quality_pose_math", Path(__file__).with_name("prepare_lyra_source_clips.py"))
M = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(M)
D = M.deploy
API = unreal.AnimationLibrary
PROJECT = Path(unreal.Paths.project_dir()).resolve()
OUT = PROJECT / "Saved/SirisAnimationReview_20261209"
BASE = "/Game/Characters/Siris_Youyou/Animations/QualityReview20261209"
CANDIDATES = BASE + "/CandidatesV3/"
LAYERS = BASE + "/LayersV3/"
JOURNAL = OUT / "quality-candidate-preparation-v3.json"
VERSION = 3
SUPPORT_MODULE = Path(__file__).with_name("calibrate_support_strength_v3.py").resolve()
SUPPORT_CONFIG = Path(__file__).with_name("support_strength_v3.json").resolve()
V2_SUPPORT_MODULE = Path(__file__).with_name("calibrate_support_trajectories.py").resolve()
V2_PREPARATION_MODULE = Path(__file__).with_name("prepare_animation_quality_candidates.py").resolve()
UPPER_MODULE = Path(__file__).with_name("select_upper_gait_cycle.py").resolve()


def load_module(name,path):
    spec=importlib.util.spec_from_file_location(name,path)
    module=importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module


SUPPORT=load_module("quality_support_calibration_v3",SUPPORT_MODULE)
UPPER=load_module("quality_upper_cycle_selection",UPPER_MODULE)


def finish():
    unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def unit(q):
    n = math.sqrt(sum(x*x for x in q))
    if n < 1e-10:
        raise ValueError("Zero quaternion")
    return [x/n for x in q]


def inverse(q):
    x,y,z,w = unit(q)
    return [-x,-y,-z,w]


def angle(a,b):
    return math.degrees(2*math.acos(min(1,abs(sum(x*y for x,y in zip(unit(a),unit(b)))))))


def slerp(a,b,t):
    a,b=unit(a),unit(b)
    dot=sum(x*y for x,y in zip(a,b))
    if dot<0:
        b,dot=[-x for x in b],-dot
    if dot>0.9995:
        return unit([x+(y-x)*t for x,y in zip(a,b)])
    omega=math.acos(min(1,dot))
    return [(x*math.sin((1-t)*omega)+y*math.sin(t*omega))/math.sin(omega) for x,y in zip(a,b)]


def sample(seq,names,time,mesh):
    return dict(zip(names,[M.numeric(v) for v in API.get_bone_poses_for_time(seq,names,time,False,mesh)]))


def notify_records(seq):
    result=[]
    for event in API.get_animation_notify_events(seq):
        obj=event.get_editor_property("notify")
        settings={}
        if obj and obj.get_class().get_name()=="AnimNotify_LyraContextEffects":
            for prop in ["effect","location_offset","rotation_offset","vfx_properties","audio_properties","attached","socket_name","perform_trace","trace_properties"]:
                value=obj.get_editor_property(prop)
                settings[prop]=value.export_text() if isinstance(value,unreal.StructBase) else str(value)
        result.append({"name":str(event.get_editor_property("notify_name")),"class":obj.get_class().get_path_name() if obj else None,
                       "time":float(API.get_anim_notify_event_trigger_time(event)),"duration":float(API.get_anim_notify_event_duration(event)),"settings":settings})
    return result


def marker_times(seq):
    return sorted([{"name":str(x.get_editor_property("marker_name")),"time":float(x.get_editor_property("time"))}
                   for x in API.get_animation_sync_markers(seq)],key=lambda x:x["time"])


def template_cycle(template):
    markers=marker_times(template)
    for i,item in enumerate(markers):
        if item["name"]!="L":
            continue
        following=markers[i+1:]
        right=next((x for x in following if x["name"]=="R"),None)
        left=next((x for x in following if x["name"]=="L"),None)
        if right and left and item["time"]<right["time"]<left["time"]:
            return [item["time"],right["time"],left["time"]]
    # A genuine one-cycle clip can have only one L/R pair. Evaluate its wrapped
    # same-foot period using the original sequence length, never add extra steps.
    left=next((x for x in markers if x["name"]=="L"),None)
    right=next((x for x in markers if x["name"]=="R"),None)
    if len(markers)==2 and left and right:
        length=float(template.sequence_length)
        r=right["time"] if right["time"]>left["time"] else right["time"]+length
        return [left["time"],r,left["time"]+length]
    raise RuntimeError("No complete L-R-L gait cycle in "+template.get_path_name())


def periodic_template_pose(template,names,mesh,phase,interval,first,last):
    start,_,end=interval
    time=start+(end-start)*phase
    pose=sample(template,names,time % float(template.sequence_length),mesh)
    # Remove only the measured endpoint drift across the selected gait cycle.
    # All local channels, including template pelvis, close before CS evaluation.
    for bone in names:
        p,q,s=pose[bone]
        a,b=first[bone],last[bone]
        correction=M.qmul(inverse(b[1]),a[1])
        pose[bone]=([p[i]-phase*(b[0][i]-a[0][i]) for i in range(3)],
                    unit(M.qmul(q,slerp([0,0,0,1],correction,phase))),
                    [s[i]-phase*(b[2][i]-a[2][i]) for i in range(3)])
    return pose


def prepare_clip(entry,mapping,basis,phase_entry,mesh,names,parents):
    original=D.load(entry["replace"],unreal.AnimSequence)
    deployed=D.load(mapping["destination"],unreal.AnimSequence)
    name=deployed.get_name()
    target_path=CANDIDATES+name
    aerial=bool(entry.get("aerial_loop"))
    source=original if aerial else D.load(basis,unreal.AnimSequence)
    is_cycle=entry["role"]=="cycle"
    rifle="_Rifle_" in name
    template_path=entry["replace"]
    if "IdleBreak" in name:
        # Keep weapon-safe/empty-hand breathing while retaining the native
        # lower-body idle-break gesture; do not play a fidget backwards.
        template_path=("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/MM_Rifle_Idle_Hipfire" if rifle
                       else "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/MM_Unarmed_Idle_Ready")
    template=original if aerial else D.load(template_path,unreal.AnimSequence)
    return {"entry":entry,"mapping":mapping,"source":source,"original":original,"deployed":deployed,
            "target_path":target_path,"aerial":aerial,"cycle":is_cycle,"template":template,
            "phase":phase_entry,"names":names,"parents":parents,"mesh":mesh}


def bake(job):
    source,original,existing,template=job["source"],job["original"],job["deployed"],job["template"]
    target=D.duplicate(original if job["aerial"] else existing,job["target_path"])
    if job["aerial"]:
        return target,{"mode":"original_lyra_aerial_loop_fallback","reason":"Current native StartLoop endpoint differs from original jump start by about 39cm pelvis/65cm foot; retain coherent Lyra aerial family.","fallback_source":D.package(original)}
    names,parents,mesh=job["names"],job["parents"],job["mesh"]
    length=float(source.sequence_length)
    if abs(length-float(existing.sequence_length))>0.001:
        raise RuntimeError("Native duration changed; existing notify timing cannot be reused")
    rate=120 if job["cycle"] else 60 if "IdleBreak" in existing.get_name() else 30
    count=round(length*rate)+1
    if abs((count-1)/rate-length)>0.001:
        raise RuntimeError("Cannot preserve source length at selected bake rate")
    upper=[]
    for bone in names:
        p=bone
        while p!="None":
            if p=="spine_01":
                upper.append(bone)
                break
            p=parents[p]
    old_velocity=job["entry"].get("root_velocity_cm_s",[0,0,0])
    velocity=[-old_velocity[1],old_velocity[0],old_velocity[2]]
    support_model=job.get("support_model")
    if support_model and (abs(support_model["length"]-length)>0.001 or
                          math.dist(support_model["velocity_cm_s"],velocity)>0.001 or
                          support_model["source_asset"]!=D.package(source)):
        raise RuntimeError("Support calibration source, duration or velocity mismatch")
    support_summary={side:{"corrected_frames":0,"max_weight":0.0,"max_correction_cm":0.0,
                           "max_residual_cm":0.0,"max_foot_orientation_error_degrees":0.0,
                           "max_height_change_cm":0.0,"max_segment_length_change_cm":0.0}
                     for side in ["l","r"]} if support_model else None
    interval=None
    upper_selection=None
    native_phase={}
    if job["cycle"]:
        interval=template_cycle(template)
        # Restrict this revision's upper-body experiment to the observed
        # forward-rifle Cycle-to-Stop regression; retain other V1 choices.
        if existing.get_name()=="SF_Rifle_Jog_Fwd":
            upper_selection=UPPER.select_cycle(marker_times(template),float(template.sequence_length),
                lambda t:{"component":M.worlds(sample(template,names,t,mesh),names,parents)})
            interval=upper_selection["selected_interval"]
            upper_selection["sampling"]="Exact UE AnimationLibrary poses during candidate preparation"
        native_phase={side:float(job["phase"]["feet"][side]["support_constrained_candidate"]["phase"]) for side in ["L","R"]}
        right_phase=(native_phase["R"]-native_phase["L"])%1
        if not 0.1<right_phase<0.9:
            raise RuntimeError("Degenerate candidate gait marker interval")
        first=sample(template,names,interval[0] % float(template.sequence_length),mesh)
        last=sample(template,names,interval[2] % float(template.sequence_length),mesh)
        template_right_phase=(interval[1]-interval[0])/(interval[2]-interval[0])
    tracks={bone:[] for bone in names}
    max_orientation_error=0.0
    max_grip_error=0.0
    for frame in range(count):
        time=length*frame/(count-1)
        local=sample(source,names,time,mesh)
        if job["cycle"]:
            u=(time/length-native_phase["L"])%1
            template_phase=(u/right_phase*template_right_phase) if u<=right_phase else template_right_phase+(u-right_phase)/(1-right_phase)*(1-template_right_phase)
            tpose=periodic_template_pose(template,names,mesh,template_phase,interval,first,last)
        else:
            # A short breathing segment traversed forward/back gives closed
            # idle endpoints without compressing a long idle/fidget performance.
            span=min(length,float(template.sequence_length))
            template_time=0.5*(1-math.cos(2*math.pi*time/length))*span
            tpose=sample(template,names,template_time,mesh)
        template_world=M.worlds(tpose,names,parents)
        for bone in upper:
            local[bone]=tpose[bone]
        p,q,s=local["root"]
        if angle(q,[0,0,0,1])>0.5:
            raise RuntimeError("Basis source root orientation is not normalized to Manny; refusing compensation")
        local["root"]=([p[i]+velocity[i]*time for i in range(3)],q,s)
        world=M.worlds(local,names,parents)
        desired=M.qmul(world["root"][1],M.qmul(inverse(template_world["root"][1]),template_world["spine_01"][1]))
        p,_,s=local["spine_01"]
        local["spine_01"]=(p,unit(M.qmul(inverse(world[parents["spine_01"]][1]),desired)),s)
        world=M.worlds(local,names,parents)
        for bone in ["spine_01","spine_05","head","hand_l","hand_r"]:
            actual=M.qmul(inverse(world["root"][1]),world[bone][1])
            expected=M.qmul(inverse(template_world["root"][1]),template_world[bone][1])
            max_orientation_error=max(max_orientation_error,angle(actual,expected))
        grip=M.relative(world["hand_l"],world["hand_r"])
        reference_grip=M.relative(template_world["hand_l"],template_world["hand_r"])
        max_grip_error=max(max_grip_error,math.dist(grip[0],reference_grip[0]))
        if support_model:
            before_local=dict(local)
            before_world=world
            details=SUPPORT.apply_to_pose(support_model,time,local,names,parents,
                "Rifle" if "_Rifle_" in existing.get_name() else "Unarmed")
            allowed={part+"_"+side for side in ["l","r"] for part in ["thigh","calf","foot"]}
            if any(local[b]!=before_local[b] for b in names if b not in allowed) or any(
                    local[b][0]!=before_local[b][0] or local[b][2]!=before_local[b][2] for b in allowed):
                raise RuntimeError("Support calibration changed a protected local channel")
            world=M.worlds(local,names,parents)
            for side,detail in details.items():
                stats=support_summary[side]
                foot="foot_"+side
                stats["corrected_frames"]+=int(detail["correction_cm"]>1e-8)
                stats["max_weight"]=max(stats["max_weight"],detail["weight"])
                stats["max_correction_cm"]=max(stats["max_correction_cm"],detail["correction_cm"])
                stats["max_residual_cm"]=max(stats["max_residual_cm"],detail.get("residual_cm",0.0))
                stats["max_foot_orientation_error_degrees"]=max(stats["max_foot_orientation_error_degrees"],
                    angle(before_world[foot][1],world[foot][1]))
                stats["max_height_change_cm"]=max(stats["max_height_change_cm"],abs(world[foot][0][2]-before_world[foot][0][2]))
                for a,b in [("thigh_"+side,"calf_"+side),("calf_"+side,foot)]:
                    stats["max_segment_length_change_cm"]=max(stats["max_segment_length_change_cm"],
                        abs(math.dist(world[a][0],world[b][0])-math.dist(before_world[a][0],before_world[b][0])))
                if stats["max_height_change_cm"]>0.001 or stats["max_foot_orientation_error_degrees"]>0.01 or stats["max_segment_length_change_cm"]>0.001:
                    raise RuntimeError("Support calibration violated ankle/leg geometry invariants")
        for helper,actual in [("ik_foot_l","foot_l"),("ik_foot_r","foot_r"),("ik_hand_gun","hand_r"),("ik_hand_l","hand_l"),("ik_hand_r","hand_r")]:
            local[helper]=M.relative(world[actual],world[parents[helper]])
            world[helper]=world[actual]
        for bone in names:
            if not all(math.isfinite(x) for channel in local[bone] for x in channel):
                raise RuntimeError("Nonfinite candidate track: "+bone)
            tracks[bone].append(local[bone])
    if max_orientation_error>0.01 or max_grip_error>0.001:
        raise RuntimeError("Upper-body component compensation failed")
    before_notifies=notify_records(existing)
    controller=target.get_editor_property("controller")
    current=set(str(x).lower() for x in API.get_animation_track_names(target))
    controller.open_bracket("Prepare isolated Siris quality candidate",False)
    try:
        controller.set_frame_rate(unreal.FrameRate(rate,1),False)
        controller.set_number_of_frames(unreal.FrameNumber(count-1),False)
        for bone in names:
            M.set_keys(controller,bone,tracks[bone],current)
    finally:
        controller.close_bracket(False)
    finish()
    if job["cycle"]:
        API.set_root_motion_enabled(target,True)
        API.set_is_root_motion_lock_forced(target,True)
        API.set_root_motion_lock_type(target,API.get_root_motion_lock_type(original))
        API.remove_all_animation_sync_markers(target)
        track="SirisQualitySync"
        API.add_animation_notify_track(target,track)
        for side in ["L","R"]:
            API.add_animation_sync_marker(target,side,native_phase[side]*length,track)
    if notify_records(target)!=before_notifies:
        raise RuntimeError("FootPlant/context notification timing or settings changed")
    return target,{"mode":"native_lower_plus_component_compensated_lyra_upper","source":D.package(source),
                   "upper_template":D.package(template),"upper_template_cycle_L_R_L_seconds":interval,
                   "upper_cycle_selection":upper_selection,
                   "upper_cycle_endpoint_drift_closed":bool(interval),"native_sync_phase":native_phase,
                   "support_calibration":({"model":support_model,"feet":support_summary,
                       "report":job["support_report"],"protected_local_channels_unchanged":True,
                       "strength_by_foot":{side:SUPPORT.strength_for(support_model,
                           "Rifle" if "_Rifle_" in existing.get_name() else "Unarmed",side) for side in ["l","r"]},
                       "status":"Precompression geometry only; requires independent compressed-pose and full-graph verification."} if support_model else None),
                   "root_velocity_cm_s":velocity,"root_velocity_status":"Prior inferred speed rotated +90 degrees; requires independent stance calibration review.",
                   "bake_rate_hz":rate,"key_count":count,"length":length,
                   "max_component_upper_rotation_error_degrees":max_orientation_error,"max_relative_grip_error_cm":max_grip_error,
                   "notify_records_preserved":before_notifies,"sync_markers":marker_times(target),
                   "phase_status":"Support-constrained candidate from historical samples; candidate-only pending Basis and runtime validation."}


def main():
    command=unreal.SystemLibrary.get_command_line()
    if not unreal.SystemLibrary.get_engine_version().startswith("5.9.0-60738873") or not all(x in command.lower() for x in ["-run=pythonscript","-unattended","-nullrhi"]):
        raise RuntimeError("Requires fresh unattended nullrhi UE5.9.0 Python commandlet")
    preparation_path=PROJECT/"Saved/SirisYouyouAnimation/lyra-preparation-input.json"
    mapping_path=PROJECT/"Saved/SirisYouyouAnimation/snowbreak-deployment-mapping.json"
    basis_path=OUT/"BasisProbe/basis-probe-report.json"
    phase_path=PROJECT/"Docs/SirisYouyouAnimation/transition-phase-review.json"
    support_path=OUT/"support-trajectory-calibration.json"
    upper_path=OUT/"upper-cycle-selection.json"
    strength_path=OUT/"support-strength-v3-validation.json"
    strength_report=read(strength_path)
    strength_config=read(SUPPORT_CONFIG)
    expected_strength={"version":3,"style":"Rifle","source_suffixes":["shoot_run_b_Manny","shoot_run_l_Manny"],
                       "side":"r","planar_correction_strength":0.5,"default_strength":1.0}
    if any(strength_config.get(k)!=v for k,v in expected_strength.items()) or strength_report.get("config")!=strength_config:
        raise RuntimeError("V3 must change only Rifle backward/left right-foot strength to 0.5")
    support_report,upper_report=read(support_path),read(upper_path)
    report_input_hashes={}
    for path,data in [(support_path,support_report),(upper_path,upper_report),(strength_path,strength_report)]:
        if data.get("analysis_completed") is not True or data.get("errors"):
            raise RuntimeError("Completed, error-free candidate analysis required: "+str(path))
        if not data.get("input_sha256"):
            raise RuntimeError("Candidate analysis lacks input provenance: "+str(path))
        for source,digest in data["input_sha256"].items():
            if D.sha256(Path(source))!=digest:
                raise RuntimeError("Stale candidate analysis input: "+source)
            report_input_hashes[source]=digest
    support_models={x["source_asset"]:x["model"] for x in support_report["clips"]}
    if len(support_models)!=2 or {x["suffix"] for x in support_report["clips"]}!={"b","l"}:
        raise RuntimeError("Expected exactly backward and left support models")
    basis_report=read(basis_path)
    if basis_report.get("success") is not True or basis_report.get("errors"):
        raise RuntimeError("Successful BasisProbe report required")
    phase_report=read(phase_path)
    if phase_report.get("analysis_completed") is not True:
        raise RuntimeError("Completed phase analysis required")
    basis_by_native={Path(x["fbx"]).stem:x["target_asset"] for x in basis_report["clips"]}
    mapping={x["replace"]:x for x in read(mapping_path)["mappings"]}
    phases={x["replace"]:x for x in phase_report["clips"]}
    entries=read(preparation_path)["clips"]
    mesh=D.load("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny",unreal.SkeletalMesh)
    modifier=unreal.SkeletonModifier()
    assert modifier.set_skeletal_mesh(mesh)
    names=[str(x) for x in modifier.get_all_bone_names()]
    parents={name:str(modifier.get_parent_name(name)) for name in names}
    jobs=[]
    for entry in entries:
        native=Path(entry["source_file"]).stem
        path=None if entry.get("aerial_loop") else basis_by_native.get(native)
        if not entry.get("aerial_loop") and (not path or not path.startswith(BASE+"/BasisManny/")):
            raise RuntimeError("Missing basis-corrected source: "+native)
        job=prepare_clip(entry,mapping[entry["replace"]],path,phases.get(entry["replace"]),mesh,names,parents)
        job["support_model"]=support_models.get(D.package(job["source"]))
        job["support_report"]=str(support_path)
        jobs.append(job)
    if len(jobs)!=17 or sum(x["aerial"] for x in jobs)!=4:
        raise RuntimeError("Expected 13 adapted slots and 4 aerial fallbacks")
    if sum(bool(x["support_model"]) for x in jobs)!=4:
        raise RuntimeError("Expected support calibration in exactly four backward/left slots")
    protected={D.package(obj) for job in jobs for obj in [job["source"],job["original"],job["deployed"],job["template"]]}
    protected.update(D.LAYER_DESTINATIONS.values())
    protected.update(D.WEAPONS+[D.PART,D.package(mesh),"/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base","/Game/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase"])
    hashes={str(D.asset_file(p)):D.sha256(D.asset_file(p)) for p in protected}
    # V1 and V2 outputs remain untouched and fingerprinted as comparison evidence.
    for namespace in ["Candidates","Layers","CandidatesV2","LayersV2"]:
        directory=PROJECT/"Content/Characters/Siris_Youyou/Animations/QualityReview20261209"/namespace
        for path in directory.rglob("*"):
            if path.is_file():
                hashes[str(path)]=D.sha256(path)
    config_hashes={str(p):D.sha256(p) for p in [preparation_path,mapping_path,basis_path,phase_path,
        support_path,upper_path,strength_path,SUPPORT_CONFIG,SUPPORT_MODULE,V2_SUPPORT_MODULE,V2_PREPARATION_MODULE,UPPER_MODULE,Path(__file__).resolve()]}
    config_hashes.update(report_input_hashes)
    old=read(JOURNAL) if JOURNAL.exists() else {}
    owned=old.get("assets",{}) if old.get("version")==VERSION else {}
    report={"version":VERSION,"success":False,"errors":[],"assets":dict(owned),"clips":[],"layers":[],
            "protected_input_hashes":hashes,"configuration_hashes":config_hashes,"runtime_selection_modified":False,
            "requires_independent_pose_phase_state_machine_validation":True}
    def checkpoint():
        OUT.mkdir(parents=True,exist_ok=True)
        JOURNAL.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    def fingerprint(recipe):
        return hashlib.sha256(json.dumps({"version":VERSION,"recipe":recipe,"config":config_hashes,"inputs":hashes},sort_keys=True).encode()).hexdigest()
    def reuse(path,stamp,cls):
        if not unreal.EditorAssetLibrary.does_asset_exist(path) and not D.asset_file(path).exists():
            return None
        record=owned.get(path)
        if not record or record["fingerprint"]!=stamp or D.sha256(D.asset_file(path))!=record["sha256"]:
            raise RuntimeError("Refusing overwrite of non-owned or changed candidate: "+path)
        return D.load(path,cls)
    def save(asset,stamp,detail):
        path=D.package(asset)
        if not path.startswith((CANDIDATES,LAYERS)):
            raise RuntimeError("Candidate save escaped isolated namespace")
        finish()
        if not unreal.EditorAssetLibrary.save_loaded_asset(asset,False):
            raise RuntimeError("Candidate save failed")
        finish()
        record={"fingerprint":stamp,"sha256":D.sha256(D.asset_file(path)),"detail":detail}
        report["assets"][path]=record
        owned[path]=record
        checkpoint()
    try:
        replacements={}
        for job in jobs:
            stamp=fingerprint({"entry":job["entry"],"source":D.package(job["source"]),"template":D.package(job["template"]),"phase":job["phase"],"support_model":job["support_model"]})
            target=reuse(job["target_path"],stamp,unreal.AnimSequence)
            if target:
                detail=owned[job["target_path"]]["detail"]
            else:
                target,detail=bake(job)
                save(target,stamp,detail)
            report["clips"].append({"replace":job["entry"]["replace"],"previous_deployed":D.package(job["deployed"]),"candidate":D.package(target),"detail":detail})
            replacements[job["deployed"].get_path_name()]=target
            checkpoint()
        for kind,source_path in D.LAYER_DESTINATIONS.items():
            source=D.load(source_path,unreal.AnimBlueprint)
            if source.get_nodes_of_class(unreal.AnimGraphNode_Base):
                raise RuntimeError("Concrete source layer has local graph overrides; explicit adapter required")
            destination=LAYERS+source.get_name()
            stamp=fingerprint({"layer":source_path,"replacements":{old:D.package(new) for old,new in replacements.items()}})
            clone=reuse(destination,stamp,unreal.AnimBlueprint)
            if not clone:
                clone=D.duplicate(source,destination)
                D.compile_blueprint(clone)
                cdo=unreal.get_default_object(clone.generated_class())
                for prop,value in D.cdo_reference_properties(source).items():
                    cdo.set_editor_property(prop,D.replace_value(value,replacements))
                D.compile_blueprint(clone)
                after=D.cdo_reference_properties(clone)
                for prop,value in D.cdo_reference_properties(source).items():
                    expected=[replacements[x].get_path_name() if x in replacements else x for x in D.references(value)]
                    if prop not in after or D.references(after[prop])!=expected:
                        raise RuntimeError("Candidate layer changed unexpected reference: "+prop)
                if unreal.BlueprintEditorLibrary.get_blueprint_parent_class(source)!=unreal.BlueprintEditorLibrary.get_blueprint_parent_class(clone):
                    raise RuntimeError("Candidate layer changed Lyra parent architecture")
                save(clone,stamp,{"source":source_path,"parent_preserved":True})
            report["layers"].append({"kind":kind,"source":source_path,"candidate":destination})
            checkpoint()
        changed=[path for path,digest in hashes.items() if D.sha256(Path(path))!=digest]
        if changed:
            raise RuntimeError("Protected inputs changed: "+str(changed))
        report["protected_inputs_unchanged"]=True
        report["success"]=True
        checkpoint()
        finish()
        gc.collect()
        print("SIRIS_QUALITY_CANDIDATES_V3_OK clips=17 adapted=13 aerial_fallbacks=4 layers=2")
    except Exception as exc:
        report["errors"].append(repr(exc))
        checkpoint()
        raise


if __name__=="__main__":
    main()
