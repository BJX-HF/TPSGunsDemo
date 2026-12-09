"""Compare completed dense SF/MM pose samples without UE or asset mutation."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import statistics

PROJECT = Path(__file__).resolve().parents[4]
OBSERVED = ["pelvis", "spine_01", "spine_05", "head", "hand_l", "hand_r", "foot_l", "foot_r"]
INPUTS = {}


def read(path):
    raw = path.read_bytes()
    INPUTS[str(path.resolve())] = hashlib.sha256(raw).hexdigest()
    return json.loads(raw)


def norm(q):
    length = math.sqrt(sum(x*x for x in q))
    return [x/length for x in q]


def inv(q):
    x,y,z,w = norm(q)
    return [-x,-y,-z,w]


def mul(a,b):
    x,y,z,w=a
    X,Y,Z,W=b
    return [w*X+x*W+y*Z-z*Y,w*Y-x*Z+y*W+z*X,w*Z+x*Y-y*X+z*W,w*W-x*X-y*Y-z*Z]


def rotate(q,p):
    return mul(mul(q,list(p)+[0]),inv(q))[:3]


def angle(a,b):
    return math.degrees(2*math.acos(min(1,abs(sum(x*y for x,y in zip(norm(a),norm(b)))))))


def mean_quat(values):
    first=values[0]
    hemisphere=[q if sum(x*y for x,y in zip(q,first)) >= 0 else [-x for x in q] for q in values]
    return norm([statistics.mean(q[i] for q in hemisphere) for i in range(4)])


def relative_pose(frame,bone):
    p,q,s=frame["component"][bone]
    P,Q,S=frame["component"]["root"]
    return [rotate(inv(Q),[p[i]-P[i] for i in range(3)]),mul(inv(Q),q),s]


def poses(clip,bone):
    return [relative_pose(frame,bone) for frame in clip["frames"]]


def summary(clip):
    result={}
    for bone in OBSERVED:
        values=poses(clip,bone)
        qs=[p[1] for p in values]
        mean=mean_quat(qs)
        speeds=[angle(a[1],b[1])/(tb["time"]-ta["time"]) for a,b,ta,tb in zip(values,values[1:],clip["frames"],clip["frames"][1:])]
        result[bone]={"max_rotation_from_first_degrees":max(angle(qs[0],q) for q in qs),
                      "rotation_envelope_diameter_degrees":max(angle(a,b) for a in qs for b in qs),
                      "max_rotation_speed_degrees_s":max(speeds),"mean_root_relative_rotation_xyzw":mean,
                      "mean_position_cm":[statistics.mean(p[0][i] for p in values) for i in range(3)],
                      "position_axis_ranges_cm":[max(p[0][i] for p in values)-min(p[0][i] for p in values) for i in range(3)]}
    return result


def root_vector(clip):
    first,last=clip["frames"][0]["component"]["root"][0],clip["frames"][-1]["component"]["root"][0]
    return [last[i]-first[i] for i in range(3)]


def vector_angle(a,b):
    size=math.dist(a,[0,0,0])*math.dist(b,[0,0,0])
    return math.degrees(math.acos(max(-1,min(1,sum(x*y for x,y in zip(a,b))/size)))) if size>0.01 else None


def gaps(left,right,any_exit=False):
    first=right["frames"][0]
    source=left["frames"] if any_exit else left["frames"][-1:]
    result={}
    for bone in OBSERVED:
        target=relative_pose(first,bone)
        values=[relative_pose(frame,bone) for frame in source]
        pd=[math.dist(p[0],target[0]) for p in values]
        rd=[angle(p[1],target[1]) for p in values]
        result[bone]={"position_min_cm":min(pd),"position_max_cm":max(pd),"rotation_min_degrees":min(rd),"rotation_max_degrees":max(rd)}
    return result


def main(folder,output):
    manifest=read(folder/"pose-sampling-manifest.json")
    if manifest.get("success") is not True:
        raise ValueError("Complete successful sampling manifest is required")
    clips={}
    for item in manifest["clips"]:
        path=folder/item["file"]
        if path.stem.startswith("SF_") or path.stem.startswith("MM_") and ("_Jump_" in path.stem or "_Jog_" in path.stem and not any(t in path.stem for t in ["_Start","_Stop","_Pivot"]) or "_Idle" in path.stem):
            clips[path.stem]=read(path)
    pairs=[]
    for name,clip in clips.items():
        if not name.startswith("SF_"):
            continue
        reference_name="MM_"+name[3:]
        reference=clips[reference_name]
        sf,mm=summary(clip),summary(reference)
        bias={}
        for bone in OBSERVED:
            delta=mul(sf[bone]["mean_root_relative_rotation_xyzw"],inv(mm[bone]["mean_root_relative_rotation_xyzw"]))
            x,y,z,w=delta
            bias[bone]={"mean_orientation_difference_degrees":angle(sf[bone]["mean_root_relative_rotation_xyzw"],mm[bone]["mean_root_relative_rotation_xyzw"]),
                        "mean_orientation_delta_yaw_degrees":math.degrees(math.atan2(2*(w*z+x*y),1-2*(y*y+z*z))),
                        "mean_position_difference_cm":math.dist(sf[bone]["mean_position_cm"],mm[bone]["mean_position_cm"])}
        a,b=root_vector(clip),root_vector(reference)
        pairs.append({"new":name,"reference":reference_name,"new_motion":sf,"original_motion":mm,
                      "mean_pose_difference_not_phase_matched":bias,
                      "root_displacement":{"new_cm":a,"original_cm":b,"direction_difference_degrees":vector_angle(a,b)},
                      "scope":"Rotation envelopes are phase independent. Mean-pose differences are not a matched-frame error; source clips may differ in stance and number of steps."})
    seams=[]
    for layer in ["Rifle","Unarmed"]:
        for left,right,any_exit in [("Jump_Start","Jump_Start_Loop",False),("Jump_Start_Loop","Jump_Apex",True),("Jump_Apex","Jump_Fall_Loop",False),("Jump_Fall_Loop","Jump_Fall_Land",True)]:
            mm_a,mm_b="MM_"+layer+"_"+left,"MM_"+layer+"_"+right
            sf_a,sf_b="SF_"+layer+"_"+left,"SF_"+layer+"_"+right
            new_a,new_b=sf_a if sf_a in clips else mm_a,sf_b if sf_b in clips else mm_b
            if not all(name in clips for name in [mm_a,mm_b,new_a,new_b]):
                seams.append({"layer":layer,"from":left,"to":right,"unavailable":True})
                continue
            seams.append({"layer":layer,"from":left,"to":right,"any_outgoing_loop_phase":any_exit,
                          "new_assets":[new_a,new_b],"original":gaps(clips[mm_a],clips[mm_b],any_exit),
                          "current":gaps(clips[new_a],clips[new_b],any_exit),
                          "scope":"Unblended root-relative endpoint/phase-range gaps; actual game exit time and inertialization are not evaluated."})
    report={"analysis_completed":True,"visual_inspection_performed":False,"asset_mutation":False,"pairs":pairs,"aerial_seams":seams,
            "algorithm":{
                "order":["Resolve source-goal and root-velocity forward-axis mismatch before upper-body compensation. Do not rotate the whole pelvis by 90 degrees solely because foot/root trajectories differ: the observed pelvis orientation does not have the same 90-degree bias.",
                         "For Rifle and Unarmed choose the corresponding MM slot, not universal Idle, as upper-body template.",
                         "For Jog select one complete same-foot marker-to-marker cycle; do not normalize a 3-stride MM clip into one SF stride. Match L/R gait phases piecewise.",
                         "Copy upper subtree local transforms, then set spine_01 local rotation = inverse(new pelvis component rotation) * desired MM spine_01 component rotation. Keep spine_01 local translation and new pelvis translation initially.",
                         "Rebuild hand/foot helper tracks from final FK. Preserve native lower pose and existing Lyra state machine.",
                         "For jump loops use corresponding loop upper template, close the sampled cycle seam, and compare actual outgoing/incoming state poses before changing any transition timing.",
                         "Treat Jump_Start_Loop baseline as a priority: current first pelvis is about 109.85 cm versus original 70.96 cm. Translation normalization alone cannot repair its roughly 65 cm foot mismatch. If a coherent loop/start/apex family cannot be built without changing Lyra behavior, restore the original affected loop until the compatible adaptation passes."],
                "checks":["Chest and hand component orientation errors versus selected template <=0.5 degrees after compensation.",
                          "Relative rifle hand grip error <=0.25 cm and <=0.5 degrees.",
                          "Lower-body invariance after approved coordinate correction, excluding explicitly reviewed aerial baseline adjustment.",
                          "Root-velocity direction matches original MM cardinal direction (not just nonzero speed).",
                          "Measure gameplay transition velocity and phase; endpoint distance alone is not a final quality verdict."]},
            "input_files":[{"path":path,"sha256":digest} for path,digest in INPUTS.items()]}
    report["direction_alignment_evidence"]=[{
        "new":pair["new"],"root_direction_error_degrees":pair["root_displacement"]["direction_difference_degrees"],
        "pelvis_mean_orientation_error_degrees":pair["mean_pose_difference_not_phase_matched"]["pelvis"]["mean_orientation_difference_degrees"],
        "new_left_foot_xyz_range_cm":pair["new_motion"]["foot_l"]["position_axis_ranges_cm"],
        "original_left_foot_xyz_range_cm":pair["original_motion"]["foot_l"]["position_axis_ranges_cm"]}
        for pair in pairs if "_Jog_" in pair["new"]]
    report["input_files_unchanged"]=all(hashlib.sha256(Path(path).read_bytes()).hexdigest()==digest for path,digest in INPUTS.items())
    if not report["input_files_unchanged"]:
        raise RuntimeError("Evidence inputs changed during analysis")
    output.write_text(json.dumps(report,indent=2)+"\n",encoding="utf-8")
    print(json.dumps({"report":str(output),"pairs":len(pairs),"aerial_seams":len(seams),"inputs_unchanged":True}))


if __name__ == "__main__":
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--input",type=Path,default=PROJECT/"Saved/SirisAnimationReview_20261209")
    parser.add_argument("--out",type=Path,default=PROJECT/"Docs/SirisYouyouAnimation/upper-body-sample-comparison.json")
    args=parser.parse_args()
    main(args.input.resolve(),args.out.resolve())
