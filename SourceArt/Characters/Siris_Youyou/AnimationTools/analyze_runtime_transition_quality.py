"""Compare controlled Lyra graph traces; never infer visual acceptance.

python analyze_runtime_transition_quality.py --before before.json --after after.json
    --stock stock.json --out comparable-metrics.json

Classifies samples using actual LocomotionSM weights and active transitions,
not just the planned stimulus. Estimates ankle support/sliding, not sole contact.
Does not import Unreal, modify assets, or rewrite input traces.
"""
import argparse
import hashlib
import json
import math
from collections import defaultdict
from pathlib import Path

REQUIRED_STATES = {"Idle", "Start", "Cycle", "Stop", "JumpStart", "FallLoop", "FallLand"}
EXPECTED_BONES = {"source_bones": {"pelvis", "spine_03", "hand_l", "hand_r", "foot_l", "foot_r", "ik_foot_l", "ik_foot_r"},
                  "target_bones": {"腰", "上半身2", "手首_L", "手首_R", "足首D_L", "足首D_R"}}
FOOT_NAMES = {"source_bones": ("foot_l", "foot_r"), "target_bones": ("足首D_L", "足首D_R")}
TRANSITION_STATES = {"Start", "Stop", "Pivot", "JumpStart", "JumpApex", "FallLand", "EndInAir"}


def percentile(values, fraction):
    ordered = sorted(values)
    if not ordered:
        return None
    index = (len(ordered)-1)*fraction
    lo = int(index)
    hi = min(lo+1,len(ordered)-1)
    return ordered[lo]*(1-(index-lo))+ordered[hi]*(index-lo)


def stats(values):
    if not values:
        return {"count":0,"min":None,"median":None,"p95":None,"p99":None,"max":None,"mean":None}
    return {"count":len(values),"min":min(values),"median":percentile(values,.5),
            "p95":percentile(values,.95),"p99":percentile(values,.99),"max":max(values),"mean":sum(values)/len(values)}


def quaternion_angle(a,b):
    an = math.sqrt(sum(x*x for x in a))
    bn = math.sqrt(sum(x*x for x in b))
    if an<1e-8 or bn<1e-8:
        raise ValueError("Degenerate quaternion in trace")
    cosine = min(1.0,max(0.0,abs(sum(x*y for x,y in zip(a,b)))/(an*bn)))
    return math.degrees(2*math.acos(cosine))


def actual_state(frame):
    machines = [m for m in frame["state_machines"] if m["machine"]=="LocomotionSM"]
    if len(machines)!=1:
        raise ValueError("Expected one actual LocomotionSM, found "+str(len(machines)))
    machine = machines[0]
    weights = machine["weights"]
    if not weights or not all(math.isfinite(float(v)) for v in weights.values()):
        raise ValueError("Missing/nonfinite state weights")
    dominant = max(weights,key=weights.get)
    active = [name for name,weight in weights.items() if weight>.01]
    transitioning = bool(machine["active_transition_indices"]) or len(active)>1
    if transitioning or dominant in TRANSITION_STATES:
        category = "transition"
    elif dominant=="Cycle" and weights[dominant]>=.98:
        category = "steady_cycle"
    elif dominant=="Idle" and weights[dominant]>=.98:
        category = "steady_idle"
    elif dominant in {"FallLoop","JumpStartLoop"} and weights[dominant]>=.98:
        category = "steady_air"
    else:
        category = "other"
    return {"category":category,"dominant":dominant,"weights":weights,
            "active_transition_indices":machine["active_transition_indices"],"active_states":active}


def frame_steps(previous,current,dt):
    result = {}
    for domain in EXPECTED_BONES:
        result[domain] = {}
        for bone in sorted(EXPECTED_BONES[domain]):
            metrics = {}
            for space in ("component","world"):
                before,after = previous[domain][bone][space],current[domain][bone][space]
                distance = math.dist(before["position_cm"],after["position_cm"])
                angle = quaternion_angle(before["quaternion_xyzw"],after["quaternion_xyzw"])
                metrics[space+"_step_cm"] = distance
                metrics[space+"_speed_cm_s"] = distance/dt
                metrics[space+"_step_degrees"] = angle
                metrics[space+"_angular_speed_deg_s"] = angle/dt
            result[domain][bone] = metrics
    return result


def verify_frames(run):
    frames = run["frames"]
    if len(frames)<3:
        raise ValueError("Too few trace frames")
    seen = set()
    previous_time = None
    for frame in frames:
        if previous_time is not None and frame["time_seconds"]<=previous_time:
            raise ValueError("Trace times not strictly increasing")
        previous_time = frame["time_seconds"]
        for field in ("time_seconds","actor_yaw_degrees","ground_distance_cm"):
            if not math.isfinite(frame[field]):
                raise ValueError("Nonfinite "+field)
        for field in ("velocity_cm_s","acceleration_cm_s2"):
            if not all(math.isfinite(v) for v in frame[field]):
                raise ValueError("Nonfinite stimulus vector")
        for domain,names in EXPECTED_BONES.items():
            if not names.issubset(frame[domain]):
                raise ValueError("Missing expected bones: "+str(names-set(frame[domain])))
            for bone in names:
                for space in ("component","world"):
                    pose = frame[domain][bone][space]
                    if len(pose["position_cm"])!=3 or len(pose["quaternion_xyzw"])!=4:
                        raise ValueError("Invalid pose dimensions")
                    if not all(math.isfinite(v) for values in pose.values() for v in values):
                        raise ValueError("Nonfinite bone pose")
                    quaternion_angle(pose["quaternion_xyzw"],pose["quaternion_xyzw"])
        seen.update(actual_state(frame)["active_states"])
    return seen


def compare_stimuli(reference,other):
    if len(reference)!=len(other):
        raise ValueError("Trace frame counts differ")
    for a,b in zip(reference,other):
        if a["frame"]!=b["frame"] or a["stimulus"]!=b["stimulus"] or a["movement_mode"]!=b["movement_mode"]:
            raise ValueError("Trace stimulus/frame/movement mode differs at "+str(a["frame"]))
        for field in ("time_seconds","actor_yaw_degrees"):
            if abs(a[field]-b[field])>1e-5:
                raise ValueError("Trace "+field+" differs at "+str(a["frame"]))
        for field in ("velocity_cm_s","acceleration_cm_s2"):
            if math.dist(a[field],b[field])>1e-4:
                raise ValueError("Trace "+field+" differs at "+str(a["frame"]))


def summarize_run(run,ankle_band):
    frames = run["frames"]
    seen = verify_frames(run)
    classified = [actual_state(frame) for frame in frames]
    groups = defaultdict(lambda:defaultdict(lambda:defaultdict(lambda:defaultdict(list))))
    coverage = defaultdict(lambda:defaultdict(int))
    stimulus_boundaries,state_boundaries = [],[]
    support = defaultdict(lambda:defaultdict(lambda:defaultdict(list)))
    # Absolute ankle heights are retained alongside relative low-envelope gates.
    # A gate per run cannot itself prove ground clearance or absence of clipping.
    foot_heights = {}
    for domain,bones in FOOT_NAMES.items():
        for bone in bones:
            heights = [f[domain][bone]["world"]["position_cm"][2] for f,s in zip(frames,classified)
                       if s["category"]=="steady_cycle" and f["movement_mode"]==1]
            if not heights:
                raise ValueError("No steady walking Cycle samples for ankle analysis")
            foot_heights[(domain,bone)] = {"absolute_height_cm":stats(heights),
                "low_envelope_p05_cm":percentile(heights,.05),"height_gate_cm":percentile(heights,.05)+ankle_band}
    for i,(frame,state) in enumerate(zip(frames,classified)):
        coverage[frame["stimulus"]][state["category"]] += 1
        if i==0:
            continue
        previous,previous_state = frames[i-1],classified[i-1]
        dt = frame["time_seconds"]-previous["time_seconds"]
        step = frame_steps(previous,frame,dt)
        category = state["category"] if state["category"]==previous_state["category"] else "classification_boundary"
        key = frame["stimulus"]+"/"+category
        for domain,bones in step.items():
            for bone,metrics in bones.items():
                for metric,value in metrics.items():
                    groups[key][domain][bone][metric].append(value)
        event = {"frame":frame["frame"],"time_seconds":frame["time_seconds"],"dt_seconds":dt,
            "previous_stimulus":previous["stimulus"],"stimulus":frame["stimulus"],
            "previous_state":previous_state,"state":state,"bone_steps":step}
        if frame["stimulus"]!=previous["stimulus"]:
            stimulus_boundaries.append(event)
        if state["dominant"]!=previous_state["dominant"] or bool(state["active_transition_indices"])!=bool(previous_state["active_transition_indices"]):
            state_boundaries.append(event)
        # Centered WS velocity for actual steady Cycle samples only. Both
        # neighbours must also be steady Cycle, so transitions are not silently
        # counted as support. No synthetic stride/root speed is used here.
        if i>=len(frames)-1 or state["category"]!="steady_cycle" or previous_state["category"]!="steady_cycle" or classified[i+1]["category"]!="steady_cycle" or frame["movement_mode"]!=1:
            continue
        after = frames[i+1]
        span = after["time_seconds"]-previous["time_seconds"]
        for domain,bones in FOOT_NAMES.items():
            for bone in bones:
                point = frame[domain][bone]["world"]["position_cm"]
                a,b = previous[domain][bone]["world"]["position_cm"],after[domain][bone]["world"]["position_cm"]
                velocity = [(b[k]-a[k])/span for k in range(3)]
                if point[2]<=foot_heights[(domain,bone)]["height_gate_cm"] and abs(velocity[2])<=30:
                    support[frame["stimulus"]][domain][bone].append({"frame":frame["frame"],"ankle_world_height_cm":point[2],
                        "horizontal_world_speed_cm_s":math.hypot(*velocity[:2]),"vertical_world_speed_cm_s":velocity[2]})
    grouped = {key:{domain:{bone:{metric:stats(values) for metric,values in metrics.items()} for bone,metrics in bones.items()}
                    for domain,bones in domains.items()} for key,domains in groups.items()}
    support_summary = {stimulus:{domain:{bone:{"support_sample_count":len(samples),
        "estimated_horizontal_sliding_cm_s":stats([x["horizontal_world_speed_cm_s"] for x in samples]),
        "absolute_ankle_height_cm":stats([x["ankle_world_height_cm"] for x in samples]),
        "samples":samples} for bone,samples in bones.items()} for domain,bones in domains.items()} for stimulus,domains in support.items()}
    return {"layer_class":run["layer_class"],"frame_count":len(frames),"actual_states":sorted(seen),
        "missing_required_states":sorted(REQUIRED_STATES-seen),"classification_coverage_by_stimulus":dict(coverage),
        "grouped_bone_metrics":grouped,"stimulus_boundaries":stimulus_boundaries,"actual_state_boundaries":state_boundaries,
        "ankle_support_definition":{"ankle_band_cm":ankle_band,"max_absolute_vertical_speed_cm_s":30,
            "selection":"Actual steady Cycle at frame and both neighbours; Walking mode; ankle height <= run-specific steady-Cycle p05 + band. Not sole contact."},
        "ankle_height_baselines":{domain:{bone:foot_heights[(domain,bone)] for bone in bones} for domain,bones in FOOT_NAMES.items()},
        "ankle_support_estimates":support_summary}


def comparisons(results):
    comparisons = {}
    for style in results["before"]:
        variants = {name:results[name][style] for name in results}
        common = set.intersection(*(set(v["grouped_bone_metrics"]) for v in variants.values()))
        records = []
        for group in sorted(common):
            for domain,bones in variants["before"]["grouped_bone_metrics"][group].items():
                for bone,metrics in bones.items():
                    for metric in metrics:
                        values = {name:variant["grouped_bone_metrics"][group][domain][bone][metric] for name,variant in variants.items()}
                        before,after = values["before"]["p95"],values["after"]["p95"]
                        records.append({"group":group,"domain":domain,"bone":bone,"metric":metric,"values":values,
                            "after_minus_before_p95":after-before,
                            "after_over_before_p95":after/before if abs(before)>1e-8 else None})
        comparisons[style] = {"common_groups":sorted(common),
            "variant_specific_groups":{name:sorted(set(v["grouped_bone_metrics"])-common) for name,v in variants.items()},
            "metrics":records}
    return comparisons


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    for name in ("before","after","stock","out"):
        parser.add_argument("--"+name,type=Path,required=True)
    parser.add_argument("--ankle-band-cm",type=float,default=3.0)
    args = parser.parse_args()
    if not 0<args.ankle_band_cm<=10:
        raise ValueError("Ankle band must be in (0,10] cm")
    paths = {name:getattr(args,name).resolve(strict=True) for name in ("before","after","stock")}
    if args.out.resolve() in paths.values():
        raise ValueError("Output may not overwrite any input")
    report = {"analysis_completed":False,"input_and_coverage_valid":False,"errors":[],"visual_inspection_performed":False,
        "scope":"Comparative numeric observations of controlled graph stimuli; no automatic quality or visual pass claim.",
        "limitations":["High bone velocities during valid jumps/turns can be intentional; review actual state and stimulus context.",
            "Different actual-state durations produce different classified sample counts even with identical motion inputs.",
            "Ankle support estimates are not sole contact, foot collision, or proof of foot sliding visible to a player.",
            "Source pose values include Lyra skeletal controls; target values also include retargeting and dynamic bones.",
            "A reduced metric is not by itself evidence of a better animation; static/frozen poses can also reduce velocity."],
        "inputs":{},"results":{}}
    try:
        traces = {}
        for name,path in paths.items():
            raw = path.read_bytes()
            trace = json.loads(raw.decode("utf-8-sig"))
            report["inputs"][name] = {"path":str(path),"sha256":hashlib.sha256(raw).hexdigest(),
                "harness_success":trace.get("success"),"harness_errors":trace.get("errors",[])}
            if trace.get("success") is not True or trace.get("errors"):
                report["errors"].append(name+": harness did not pass all assertions")
            runs = {run["style"]:run for run in trace["runs"]}
            if set(runs)!={"Rifle","Unarmed"} or len(trace["runs"])!=2:
                raise ValueError("Expected unique Rifle and Unarmed runs in "+name)
            traces[name] = runs
        for style in ("Rifle","Unarmed"):
            for name in ("after","stock"):
                compare_stimuli(traces["before"][style]["frames"],traces[name][style]["frames"])
        report["identical_stimuli_confirmed"] = True
        for name,runs in traces.items():
            report["results"][name] = {}
            for style,run in runs.items():
                metrics = summarize_run(run,args.ankle_band_cm)
                report["results"][name][style] = metrics
                if metrics["missing_required_states"]:
                    report["errors"].append(name+"/"+style+": missing actual states "+str(metrics["missing_required_states"]))
        report["comparison"] = comparisons(report["results"])
        report["analysis_completed"] = True
        report["input_and_coverage_valid"] = not report["errors"]
    except Exception as exc:
        report["errors"].append(repr(exc))
    args.out.parent.mkdir(parents=True,exist_ok=True)
    args.out.write_text(json.dumps(report,ensure_ascii=False,indent=2,allow_nan=False)+"\n",encoding="utf-8")
    print(json.dumps({key:report[key] for key in ("analysis_completed","input_and_coverage_valid","errors")},ensure_ascii=False))
    if report["errors"]:
        raise SystemExit(1)


if __name__=="__main__":
    main()
