"""Read-only compressed-pose and Lyra-contract checks for isolated quality candidates.

UE 5.9.0: -run=pythonscript -unattended -nullrhi -script=<this file>
Never imports a preparation script or saves/compiles an animation asset. Sampling
uses explicit COMPRESSED evaluation and Unreal's component transforms. The old
routing script has top-level execution, so only its pure event_records function
is loaded through an AST allowlist, without executing its deployment checks.
"""
import ast
import gc
import importlib.util
import json
import math
from pathlib import Path
import unreal

PROJECT = Path(unreal.Paths.project_dir()).resolve()
OUT = PROJECT / "Saved/SirisAnimationReview_20261209"
SAVED = PROJECT / "Saved/SirisYouyouAnimation"
INPUT = OUT / "quality-candidate-preparation.json"
OUTPUT = OUT / "candidate-verification.json"
API = unreal.AnimationLibrary
POSE = unreal.AnimPoseExtensions
LIMITS = {"position_cm": 0.25, "rotation_degrees": 0.5, "scale": 0.005}
HELPERS = [("ik_foot_l", "foot_l"), ("ik_foot_r", "foot_r"),
           ("ik_hand_gun", "hand_r"), ("ik_hand_l", "hand_l"), ("ik_hand_r", "hand_r")]
READ_HASHES = {}
# AnimInstance.h: BlueprintAssignable dynamic multicast event dispatchers, not
# animation configuration values. Their Python repr identifies the wrapper
# instance and is different for each CDO even when both invocation lists are
# empty. This explicit allowlist is checked by exact reflected delegate type and
# is_bound(), not skipped. Any bound dispatcher fails closed for further review.
MONTAGE_DELEGATE_TYPES = {
    "OnMontageBlendingOut": "OnMontageBlendingOutStartedMCDelegate",
    "OnMontageBlendedIn": "OnMontageBlendedInEndedMCDelegate",
    "OnMontageStarted": "OnMontageStartedMCDelegate",
    "OnMontageEnded": "OnMontageEndedMCDelegate",
    "OnAllMontageInstancesEnded": "OnAllMontageInstancesEndedMCDelegate",
    "OnMontageSectionChanged": "OnMontageSectionChangedMCDelegate",
}

spec = importlib.util.spec_from_file_location("quality_readonly_deploy_helpers", Path(__file__).with_name("deploy_snowbreak_animation_layers.py"))
D = importlib.util.module_from_spec(spec)
spec.loader.exec_module(D)
routing_path = Path(__file__).with_name("verify_deployed_snowbreak_routing.py")
routing_ast = ast.parse(routing_path.read_text(encoding="utf-8-sig"))
event_definitions = [n for n in routing_ast.body if isinstance(n, ast.FunctionDef) and n.name == "event_records"]
if len(event_definitions) != 1:
    raise RuntimeError("Cannot safely locate pure routing event_records function")
event_namespace = {"unreal": unreal}
exec(compile(ast.Module(body=event_definitions, type_ignores=[]), str(routing_path), "exec"), event_namespace)
event_records = event_namespace["event_records"]


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def load(path, cls):
    filename = D.asset_file(path)
    READ_HASHES.setdefault(str(filename), D.sha256(filename))
    return D.load(path, cls)


def vector(v):
    return [float(v.x), float(v.y), float(v.z)]


def error(a, b):
    qa = [float(a.rotation.x), float(a.rotation.y), float(a.rotation.z), float(a.rotation.w)]
    qb = [float(b.rotation.x), float(b.rotation.y), float(b.rotation.z), float(b.rotation.w)]
    norm = math.sqrt(sum(x*x for x in qa)*sum(x*x for x in qb))
    if norm < 1e-10:
        raise ValueError("Invalid zero quaternion")
    values = {"position_cm": math.dist(vector(a.translation), vector(b.translation)),
              "rotation_degrees": math.degrees(2*math.acos(min(1, abs(sum(x*y for x,y in zip(qa,qb)))/norm))),
              "scale": max(abs(x-y) for x,y in zip(vector(a.scale3d), vector(b.scale3d)))}
    if not all(math.isfinite(x) for x in values.values()):
        raise ValueError("Nonfinite evaluated transform")
    return values


def relative(a, b):
    return unreal.MathLibrary.make_relative_transform(a, b)


def maxima(store, values, time, bone):
    for key,value in values.items():
        if value > store.get(key, {}).get("value", -1):
            store[key] = {"value": value, "time": time, "bone": bone}


def exceeded(values):
    return {k:v for k,v in values.items() if v["value"] > LIMITS[k]}


def options(mesh, locked=False):
    result = unreal.AnimPoseEvaluationOptions()
    result.set_editor_property("evaluation_type", unreal.AnimDataEvalType.COMPRESSED)
    result.set_editor_property("optional_skeletal_mesh", mesh)
    result.set_editor_property("should_retarget", True)
    result.set_editor_property("extract_root_motion", locked)
    result.set_editor_property("incorporate_root_motion_into_pose", not locked)
    result.set_editor_property("evaluate_curves", True)
    return result


def sample(sequence, time, opts, names):
    pose = POSE.get_anim_pose_at_time(sequence, float(time), opts)
    if not POSE.is_valid(pose):
        raise RuntimeError("Invalid compressed AnimPose: " + sequence.get_path_name())
    present = {str(n) for n in POSE.get_bone_names(pose)}
    missing = set(names) - present
    if missing:
        raise RuntimeError("Compressed pose missing bones: " + str(sorted(missing)))
    world = {n:POSE.get_bone_pose(pose, n, unreal.AnimPoseSpaces.WORLD) for n in names}
    return pose, world


def direction_angle(a,b):
    la,lb=math.sqrt(sum(x*x for x in a)),math.sqrt(sum(x*x for x in b))
    if min(la,lb)<1e-8:
        raise ValueError("Zero displacement cannot establish root direction")
    return math.degrees(math.acos(max(-1,min(1,sum(x*y for x,y in zip(a,b))/(la*lb)))))


def foot_axis(points, axis):
    mean=[sum(p[i] for p in points)/len(points) for i in range(2)]
    variance=[sum((p[i]-mean[i])**2 for p in points)/len(points) for i in range(2)]
    covariance=sum((p[0]-mean[0])*(p[1]-mean[1]) for p in points)/len(points)
    angle=0.5*math.atan2(2*covariance,variance[0]-variance[1])
    principal=[math.cos(angle),math.sin(angle)]
    ranges=[max(p[i] for p in points)-min(p[i] for p in points) for i in range(3)]
    return {"expected_axis":"XY"[axis],"xyz_range_cm":ranges,"xy_variance":variance,
            "principal_xy_axis":principal,"principal_angle_from_expected_degrees":math.degrees(math.acos(min(1,abs(principal[axis])))),
            "passed":variance[axis]>variance[1-axis] and ranges[axis]>1.0}


def markers(seq):
    return sorted((str(x.get_editor_property("marker_name")).casefold(),round(float(x.get_editor_property("time")),5))
                  for x in API.get_animation_sync_markers(seq))


def verify_clip(item, entry, mesh, names):
    target=load(item["candidate"],unreal.AnimSequence)
    original=load(item["replace"],unreal.AnimSequence)
    previous=load(item["previous_deployed"],unreal.AnimSequence)
    aerial=bool(entry.get("aerial_loop"))
    cycle=entry["role"]=="cycle"
    contract=original if aerial else previous
    length=float(target.sequence_length)
    keys=int(API.get_num_keys(target))
    if keys<2 or length<=0:
        raise RuntimeError("Invalid candidate duration/keys")
    r={"asset":item["candidate"],"replace":item["replace"],"aerial_fallback":aerial,"cycle":cycle,
       "length":length,"keys":keys,"sample_count":2*keys-1,"sampling":"COMPRESSED every key and interval midpoint",
       "checks":[],"failures":[],"helper_errors":{},"direct_helper_fk_errors":{},"aerial_local_errors":{},
       "aerial_component_errors":{},"curve_max_errors":{},"loop_errors_by_bone":{}}
    def check(ok,name,detail=None):
        record={"passed":bool(ok),"check":name}
        if detail is not None:
            record["detail"]=detail
        r["checks"].append(record)
        if not ok:
            r["failures"].append(record)
    check(target.get_editor_property("skeleton")==original.get_editor_property("skeleton"),"Exact Manny skeleton")
    check(str(API.get_additive_animation_type(target))==str(API.get_additive_animation_type(original)),"Additive contract")
    check(abs(length-float(contract.sequence_length))<1e-5,"Duration contract")
    check(event_records(target)==event_records(contract),"Notify names/classes/timing/effect settings preserved")
    target_curves={str(n).casefold():n for n in API.get_animation_curve_names(target,unreal.RawCurveTrackTypes.RCT_FLOAT)}
    source_curves={str(n).casefold():n for n in API.get_animation_curve_names(contract,unreal.RawCurveTrackTypes.RCT_FLOAT)}
    check(set(target_curves)==set(source_curves),"Curve names preserved")
    check(API.get_root_motion_lock_type(target)==API.get_root_motion_lock_type(original),"Root lock mode preserved")
    if cycle:
        check(API.is_root_motion_enabled(target) and API.is_root_motion_lock_forced(target),"Cycle provider enabled and forced lock")
        actual_markers=markers(target)
        wanted=sorted((side.casefold(),round(float(phase)*length,5)) for side,phase in item["detail"]["native_sync_phase"].items())
        check(actual_markers==wanted and {x[0] for x in actual_markers}=={"l","r"},"Reviewed L/R sync markers",actual_markers)
    else:
        check(API.is_root_motion_enabled(target)==API.is_root_motion_enabled(contract),"Root-motion contract")
        check(API.is_root_motion_lock_forced(target)==API.is_root_motion_lock_forced(contract),"Forced root-lock contract")
        check(markers(target)==markers(contract),"Unchanged sync markers")
    opts=options(mesh)
    feet={"foot_l":[],"foot_r":[]}
    start=None
    end=None
    root_points=[]
    for i in range(2*keys-1):
        time=length*i/(2*(keys-1))
        pose,world=sample(target,time,opts,names)
        if i==0:
            start=world
        end=world
        root_points.append(vector(world["root"].translation))
        original_pose,original_world=sample(original,time,opts,names) if aerial else (None,None)
        contract_pose=original_pose if aerial else POSE.get_anim_pose_at_time(contract,time,opts)
        for bone in names:
            # Validates all channels, not only the subset of reported maxima.
            error(world[bone],world[bone])
            if aerial:
                maxima(r["aerial_component_errors"],error(world[bone],original_world[bone]),time,bone)
                maxima(r["aerial_local_errors"],error(POSE.get_bone_pose(pose,bone,unreal.AnimPoseSpaces.LOCAL),
                    POSE.get_bone_pose(original_pose,bone,unreal.AnimPoseSpaces.LOCAL)),time,bone)
        for helper,fk in HELPERS:
            direct=error(world[helper],world[fk])
            maxima(r["direct_helper_fk_errors"].setdefault(helper,{}),direct,time,helper)
            # Original aerial helpers may have authored offsets: preserve those
            # exact original offsets rather than silently rewriting Lyra tracks.
            expected=error(relative(world[helper],world[fk]),relative(original_world[helper],original_world[fk])) if aerial else direct
            maxima(r["helper_errors"].setdefault(helper,{}),expected,time,helper)
        for foot in feet:
            feet[foot].append(vector(relative(world[foot],world["root"]).translation))
        for curve in set(target_curves)&set(source_curves):
            diff=abs(float(POSE.get_curve_weight(pose,target_curves[curve]))-float(POSE.get_curve_weight(contract_pose,source_curves[curve])))
            if not math.isfinite(diff):
                raise RuntimeError("Nonfinite compressed curve")
            r["curve_max_errors"][curve]=max(r["curve_max_errors"].get(curve,0),diff)
    check(all(x<1e-5 for x in r["curve_max_errors"].values()),"Compressed curve values preserved",r["curve_max_errors"])
    for helper,values in r["helper_errors"].items():
        check(not exceeded(values),"Frame and midpoint helper: "+helper,values)
    if aerial:
        check(not exceeded(r["aerial_local_errors"]),"Original aerial all local tracks preserved",r["aerial_local_errors"])
        check(not exceeded(r["aerial_component_errors"]),"Original aerial all component tracks preserved",r["aerial_component_errors"])
    # IdleBreak is a one-shot gesture. Every other candidate is a looping slot.
    if "IdleBreak" not in target.get_name():
        for bone in names:
            values=error(relative(start[bone],start["root"]),relative(end[bone],end["root"]))
            r["loop_errors_by_bone"][bone]=values
        bad={bone:values for bone,values in r["loop_errors_by_bone"].items() if any(values[k]>LIMITS[k] for k in LIMITS)}
        check(not bad,"All-bone root-relative loop closure",bad)
        check(error(start["root"],end["root"])["rotation_degrees"]<=LIMITS["rotation_degrees"],"Loop root orientation closure")
    if cycle:
        displacement=[root_points[-1][k]-root_points[0][k] for k in range(3)]
        _,mm_start=sample(original,0,opts,["root"])
        _,mm_end=sample(original,float(original.sequence_length),opts,["root"])
        mm_displacement=[vector(mm_end["root"].translation)[k]-vector(mm_start["root"].translation)[k] for k in range(3)]
        speed=math.sqrt(sum(x*x for x in displacement))/length
        angle=direction_angle(displacement,mm_displacement)
        r["root_direction"]={"candidate_delta_cm":displacement,"original_delta_cm":mm_displacement,"angle_degrees":angle,"speed_cm_s":speed}
        check(angle<1 and speed>10,"Root direction agrees with original and speed exceeds stride threshold",r["root_direction"])
        axis=1 if target.get_name().endswith(("Fwd","Bwd")) else 0
        r["foot_swing_axes"]={foot:foot_axis(points,axis) for foot,points in feet.items()}
        check(all(x["passed"] for x in r["foot_swing_axes"].values()),"Foot dominant root-relative swing axis agrees with cardinal name",r["foot_swing_axes"])
        locked_opts=options(mesh,True)
        lock_errors={}
        _,lock_start=sample(target,0,locked_opts,["root"])
        for i in range(17):
            time=length*i/16
            _,locked=sample(target,time,locked_opts,["root"])
            maxima(lock_errors,error(locked["root"],lock_start["root"]),time,"root")
        r["locked_root_errors"]=lock_errors
        check(not exceeded(lock_errors),"Compressed extracted root remains locked",lock_errors)
    r["success"]=not r["failures"]
    return r


def main():
    command=unreal.SystemLibrary.get_command_line().lower()
    if not unreal.SystemLibrary.get_engine_version().startswith("5.9.0-60738873") or not all(x in command for x in ["-run=pythonscript","-unattended","-nullrhi"]):
        raise RuntimeError("Requires unattended nullrhi UE5.9.0 commandlet")
    report={"success":False,"errors":[],"checks":[],"clips":[],"layers":[],"thresholds":LIMITS,
            "read_only":True,"visual_inspection_performed":False,"sampling":"Explicit COMPRESSED AnimPose API; Unreal native component-space/relative transforms",
            "scope":"Asset poses and layer contracts; this is not a full input-driven Lyra state machine playthrough."}
    def check(ok,name,detail=None):
        record={"passed":bool(ok),"check":name}
        if detail is not None:
            record["detail"]=detail
        report["checks"].append(record)
        if not ok:
            report["errors"].append(record)
    def checkpoint():
        OUT.mkdir(parents=True,exist_ok=True)
        OUTPUT.write_text(json.dumps(report,indent=2,ensure_ascii=False)+"\n",encoding="utf-8")
    try:
        prepared=read(INPUT)
        if prepared.get("success") is not True or prepared.get("errors"):
            raise RuntimeError("Successful preparation report required")
        clips=prepared["clips"]
        check(len(clips)==17 and len(prepared["layers"])==2,"17 clips and 2 candidate layers")
        check(len({x["candidate"] for x in clips})==len(clips),"Unique candidates")
        entries={x["replace"]:x for x in read(SAVED/"lyra-preparation-input.json")["clips"]}
        mesh=load("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny",unreal.SkeletalMesh)
        modifier=unreal.SkeletonModifier()
        if not modifier.set_skeletal_mesh(mesh):
            raise RuntimeError("Cannot read Manny bones")
        names=[str(n) for n in modifier.get_all_bone_names()]
        report["bone_names"]=names
        protected=dict(prepared["protected_input_hashes"])
        protected.update(read(SAVED/"lyra-animation-contracts.json")["input_files_sha256"])
        for filename,digest in protected.items():
            check(Path(filename).is_file() and D.sha256(Path(filename))==digest,"Protected input hash: "+filename)
        for path,record in prepared["assets"].items():
            check(D.sha256(D.asset_file(path))==record["sha256"],"Persisted candidate preparation hash: "+path)
        replacements={D.object_path(x["previous_deployed"]):D.object_path(x["candidate"]) for x in clips}
        for layer in prepared["layers"]:
            before=load(layer["source"],unreal.AnimBlueprint)
            after=load(layer["candidate"],unreal.AnimBlueprint)
            check("BS_UP_TO_DATE" in str(after.status),"Compiled candidate layer: "+layer["kind"])
            check(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(before)==unreal.BlueprintEditorLibrary.get_blueprint_parent_class(after),"Same Lyra parent: "+layer["kind"])
            check(not after.get_nodes_of_class(unreal.AnimGraphNode_Base),"No local graph architecture override: "+layer["kind"])
            old,new=D.cdo_reference_properties(before),D.cdo_reference_properties(after)
            check(set(old)==set(new),"Same CDO reference property set: "+layer["kind"])
            fields=[]
            for name,value in old.items():
                expected=[replacements.get(x,x) for x in D.references(value)]
                actual=D.references(new.get(name))
                check(actual==expected,"Exact candidate substitution and fallback preservation: "+layer["kind"]+"."+name)
                fields.append({"name":name,"expected":expected,"actual":actual})
            old_cdo,new_cdo=unreal.get_default_object(before.generated_class()),unreal.get_default_object(after.generated_class())
            check(str(old_cdo.get_editor_property("root_motion_mode"))==str(new_cdo.get_editor_property("root_motion_mode")),"Layer root-motion policy unchanged: "+layer["kind"])
            non_reference_fields=[]
            delegate_fields=[]
            for name in D.property_names(before):
                if name in old:
                    continue
                # Compare Blueprint-declared settings without comparing generated
                # class internals or introducing setters into this verifier.
                try:
                    a,b=old_cdo.get_editor_property(name),new_cdo.get_editor_property(name)
                except Exception:
                    continue
                if name in MONTAGE_DELEGATE_TYPES:
                    delegate_type=getattr(unreal,MONTAGE_DELEGATE_TYPES[name],None)
                    compatible=delegate_type is not None and type(a) is delegate_type and type(b) is delegate_type
                    old_bound=bool(a.is_bound()) if compatible else None
                    new_bound=bool(b.is_bound()) if compatible else None
                    detail={"name":name,"expected_type":MONTAGE_DELEGATE_TYPES[name],
                            "source_type":type(a).__name__,"candidate_type":type(b).__name__,
                            "source_is_bound":old_bound,"candidate_is_bound":new_bound,
                            "method":"Exact reflected delegate type and empty live invocation lists via is_bound()",
                            "identity_repr_not_compared":"Python wrapper identity is not serialized CDO animation configuration",
                            "bound_policy":"A bound dispatcher fails this gate; binding equivalence is not assumed."}
                    check(compatible and old_bound is False and new_bound is False,
                          "Montage delegate has identical empty bindings: "+layer["kind"]+"."+name,detail)
                    delegate_fields.append(detail)
                    continue
                if isinstance(a,unreal.StructBase):
                    a,b=a.export_text(),b.export_text()
                elif isinstance(a,unreal.Object):
                    a,b=a.get_path_name(),b.get_path_name() if b else None
                else:
                    a,b=str(a),str(b)
                check(a==b,"Unchanged non-reference CDO setting: "+layer["kind"]+"."+name)
                non_reference_fields.append(name)
            report["layers"].append({**layer,"references":fields,"non_reference_fields_checked":non_reference_fields,
                                     "montage_delegate_binding_checks":delegate_fields})
        checkpoint()
        for item in clips:
            try:
                result=verify_clip(item,entries[item["replace"]],mesh,names)
                report["clips"].append(result)
                if not result["success"]:
                    report["errors"].append({"asset":item["candidate"],"failures":result["failures"]})
            except Exception as exc:
                report["errors"].append({"asset":item["candidate"],"exception":repr(exc)})
            checkpoint()
            print("SIRIS_QUALITY_VERIFY "+item["candidate"]+" errors="+str(len(report["errors"])))
        check(len(report["clips"])==17,"All 17 completed compressed-pose verification")
        check(sum(x["cycle"] for x in report["clips"])==8,"Eight cycles verified")
        check(sum(x["aerial_fallback"] for x in report["clips"])==4,"Four aerial fallback tracks verified")
        for filename,digest in protected.items():
            check(D.sha256(Path(filename))==digest,"Protected input unchanged after validation: "+filename)
        (OUT/"candidate-runtime-list.txt").write_text("\n".join(x["candidate"] for x in clips)+"\n",encoding="utf-8")
    except Exception as exc:
        report["errors"].append({"exception":repr(exc)})
    finally:
        report["sampled_files"]=[]
        for filename,digest in READ_HASHES.items():
            actual=D.sha256(Path(filename))
            report["sampled_files"].append({"path":filename,"sha256":actual})
            check(actual==digest,"Read-only sampled file: "+filename)
        report["success"]=not report["errors"]
        checkpoint()
        gc.collect()
    if not report["success"]:
        raise RuntimeError("Candidate quality validation failed; see "+str(OUTPUT))
    print("SIRIS_QUALITY_VERIFY_OK clips=17 layers=2")


if __name__=="__main__":
    main()
