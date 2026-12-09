"""Generate explicit reviewed adaptation inputs from real import/stance audits."""
import argparse
import json
from pathlib import Path

project = Path(__file__).resolve().parents[4]
out = project / "Saved/SirisYouyouAnimation"
parser = argparse.ArgumentParser()
parser.add_argument("--with-cycles",action="store_true")
args = parser.parse_args()
imports = json.loads((out / "source-import-retarget-report.json").read_text(encoding="utf-8"))
by_name = {Path(c["fbx"]).stem:c for c in imports["clips"]}
clips = []


def add(original, native, role, rifle=False, support=None, aerial=False):
    c = by_name["girl013b_wp04a_"+native]
    layer = original.split("_")[1]
    entry = {"replace":"/Game/Characters/Heroes/Mannequin/Animations/Locomotion/"+layer+"/"+original,
        "source":c["manny_asset"],"source_file":c["fbx"],"source_file_sha256":c["fbx_sha256"],
        "original_game_asset":c["original_game_asset"],"role":role,"rifle_upper_body":rifle,
        "aerial_loop":aerial,"evidence":"Confirmed girl013b Freefin; exact imported FBX hash; V2 source-contact retarget; "
            + ("sustained aerial loop, original endpoints equal; ground IK disabled throughout." if aerial else
               "base_idle01 is a 7.2-second idle break." if native == "base_idle01" else
               "base_stand is the ordinary cyclic standing pose." if native == "base_stand" else
               "cardinal locomotion with measured foot support events and reconstructed root velocity.")}
    if support:
        mode = support["modes"]["manny"]
        if mode["asset"] != c["manny_asset"]:
            raise RuntimeError("Foot support report does not match current retarget version")
        entry["root_velocity_cm_s"] = mode["recommended_axis_projected_root_velocity_cm_s"]
        per_foot = [f["projected_support_speed_cm_s"] for f in mode["feet"].values()]
        if any(x is None for x in per_foot):
            raise RuntimeError("No observed stance velocity on one of the feet")
        # A single 20-frame running cycle has few near-horizontal stance samples.
        # Equal weighting of both feet avoids biasing towards the longer stance;
        # this minimises the worst per-foot speed mismatch when feet disagree.
        balanced = sum(per_foot)/len(per_foot)
        direction = mode["expected_direction_component_space"]
        entry["root_velocity_cm_s"] = [direction[0]*balanced,direction[1]*balanced,0.0]
        entry["root_velocity_evidence"] = {"file":str(project / "Docs/SirisYouyouAnimation/foot-support-estimates.json"),
            "sample_sha256":support["sample_sha256"],"method":"Equal-foot mean of robust opposing stance velocities; inferred in-place locomotion calibration, not authored root motion.",
            "per_foot_cm_s":per_foot,"max_relative_speed_residual":max(abs(x-balanced)/balanced for x in per_foot),
            "sampling_confidence":mode["kinematic_speed_confidence"],
            "review":"Sparse running samples; backward/left stance speeds disagree. Balanced initial animation speed; foot IK and stride warping retained. Visual sole-ground fit not inspected."}
        entry["contacts"] = [{"side":side,"time_seconds":foot["suggested_low_support_entry_seconds"],
            "sync_time_seconds":foot["inferred_velocity_reversal_phase"]*mode["duration_seconds"]} for side,foot in mode["feet"].items()]
    clips.append(entry)


add("MM_Rifle_Idle_Hipfire","base_stand","idle",True)
add("MM_Rifle_Idle_ADS","base_stand","aim",True)
add("MM_Unarmed_Idle_Ready","base_stand","idle")
add("MM_Rifle_IdleBreak_Fidget","base_idle01","idle",True)
add("MM_Unarmed_IdleBreak_Fidget","base_idle01","idle")
for layer in ["Rifle","Unarmed"]:
    add("MM_"+layer+"_Jump_Start_Loop","base_jump_loop","jump",layer == "Rifle",aerial=True)
    add("MM_"+layer+"_Jump_Fall_Loop","base_fall_loop","jump",layer == "Rifle",aerial=True)
if args.with_cycles:
    support = json.loads((project / "Docs/SirisYouyouAnimation/foot-support-estimates.json").read_text(encoding="utf-8"))
    support_by_name = {Path(c["sample_file"]).stem.removeprefix("SB_"):c for c in support["clips"]}
    for layer in ["Rifle","Unarmed"]:
        for direction, suffix in [("Fwd","f"),("Bwd","b"),("Left","l"),("Right","r")]:
            native = "base_run_loop" if layer == "Unarmed" and suffix == "f" else "shoot_run_"+suffix
            add("MM_"+layer+"_Jog_"+direction,native,"cycle",layer == "Rifle",support_by_name["girl013b_wp04a_"+native])
result = {"character":"Siris-Freefin","clips":clips,
    "fallbacks":"Start/stop/pivot and turn retain authored Lyra Distance/RemainingTurnYaw curves; ground jump transitions retain capsule-compatible vertical motion; crouch, AK47 fire/reload/equip and AimOffsets retain original weapon semantics."}
target = out / "lyra-preparation-input.json"
target.write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding="utf-8")
print(str(target)+" clips="+str(len(clips)))
