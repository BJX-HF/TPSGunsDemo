"""Offline quality evidence from archived source tracks and Manny pose samples.

No Unreal imports, process launch, UI, asset writes, or updates to older reports.
This measures source evidence; it does not certify gameplay transitions or visuals.
"""
import argparse
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import statistics

PROJECT = Path(__file__).resolve().parents[4]
SAVED = PROJECT / "Saved/SirisYouyouAnimation"
ARCHIVE = PROJECT / "SourceArt/Characters/Siris_Youyou/ExtractedAnimations/UEFormat/Base"
READ_FILES = {}


def remember(path):
    path = Path(path).resolve(strict=True)
    READ_FILES[str(path)] = hashlib.sha256(path.read_bytes()).hexdigest()
    return path


def read_json(path):
    return json.loads(remember(path).read_text(encoding="utf-8-sig"))


def angle(a, b):
    a, b = READER.unit(a), READER.unit(b)
    return math.degrees(2 * math.acos(min(1.0, abs(sum(x*y for x, y in zip(a, b))))))


def series_statistics(values, times, rotation=False):
    distance = angle if rotation else math.dist
    velocities = [distance(a, b)/(tb-ta) for a, b, ta, tb in zip(values, values[1:], times, times[1:])]
    result = {"max_excursion_from_first": max(distance(values[0], x) for x in values),
              "endpoint_difference": distance(values[0], values[-1]),
              "max_adjacent_sample_speed": max(velocities),
              "median_adjacent_sample_speed": statistics.median(velocities)}
    if not rotation:
        result.update({"first_cm": values[0], "last_cm": values[-1],
                       "mean_cm": [statistics.mean(x[i] for x in values) for i in range(3)],
                       "axis_ranges_cm": [max(x[i] for x in values)-min(x[i] for x in values) for i in range(3)]})
    return result


def source_rotations(anim, bone, frames, parent_lookup):
    chain = [bone]
    while parent_lookup[chain[-1]] is not None:
        chain.append(parent_lookup[chain[-1]])
    rotations = []
    for frame in frames:
        current = (0.0, 0.0, 0.0, 1.0)
        for name in reversed(chain):
            keys = anim["tracks"][name][1]
            current = READER.multiply(current, READER.evaluate(keys, frame, True))
        rotations.append(current)
    return rotations


def main(output):
    global READER
    reader_path = remember(PROJECT / "Tools/SirisYouyouAnimation/verify_additive_repair.py")
    spec = importlib.util.spec_from_file_location("quality_ueanim_reader", reader_path)
    READER = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(READER)
    skeleton_path = next(ARCHIVE.rglob("girl013b_wp04a_001_aim_shoot_add.uasset.*.skeleton.json"))
    skeleton = read_json(skeleton_path)["ReferenceSkeleton"]["FinalRefBoneInfo"]
    parent_lookup = {bone["Name"]: skeleton[bone["ParentIndex"]]["Name"] if bone["ParentIndex"] >= 0 else None for bone in skeleton}
    preparation = read_json(SAVED / "lyra-preparation-input.json")
    adapter_path = remember(Path(__file__).with_name("prepare_lyra_source_clips.py"))
    adapter = adapter_path.read_text(encoding="utf-8")
    source_names = sorted({Path(entry["source_file"]).stem for entry in preparation["clips"]})
    results, raw = [], {}
    for name in source_names:
        sample = read_json(SAVED / "PoseSamples" / ("SB_" + name + ".json"))["manny"]
        source = remember(next(ARCHIVE.rglob(name + ".ueanim")))
        anim = READER.read_anim(source)
        if anim["additive"] != 0:
            raise ValueError("Quality inputs must be ordinary absolute animations: " + name)
        times = [frame["time_seconds"] for frame in sample["frames"]]
        frames = [time/sample["duration_seconds"]*(anim["frames"]-1) for time in times]
        rotations = {bone: source_rotations(anim, bone, frames, parent_lookup) for bone in ["Bip001-Pelvis", "Bip001-Spine2", "Bip001-Head"]}
        positions = {bone: [frame["bones"][bone]["relative_root_cm"] for frame in sample["frames"]]
                     for bone in ["pelvis", "hand_l", "hand_r", "foot_l", "foot_r"]}
        raw[name] = {"positions": positions, "rotations": rotations}
        results.append({"source": name, "source_asset": anim["object_path"], "manny_asset": sample["asset"],
                        "duration_seconds": sample["duration_seconds"], "samples": len(times),
                        "manny_root_relative_positions_cm": {bone: series_statistics(value, times) for bone, value in positions.items()},
                        "native_component_rotations_degrees": {bone: series_statistics(value, times, True) for bone, value in rotations.items()},
                        "rotation_scope": "Original exported skeleton component rotations, not post-retarget Manny or final gameplay rotations."})

    def seam(left, right):
        a, b = raw["girl013b_wp04a_"+left], raw["girl013b_wp04a_"+right]
        return {"from": left, "to": right,
                "manny_unblended_endpoint_position_gap_cm": {bone: math.dist(a["positions"][bone][-1], b["positions"][bone][0]) for bone in a["positions"]},
                "native_unblended_endpoint_rotation_gap_degrees": {bone: angle(a["rotations"][bone][-1], b["rotations"][bone][0]) for bone in a["rotations"]},
                "scope": "Raw end-to-start pose comparison. Actual state transition timing and blending are not evaluated."}

    unarmed = [{"slot": entry["replace"], "source": Path(entry["source_file"]).stem,
                "rifle_upper_body_adaptation": entry["rifle_upper_body"],
                "source_is_shoot_run": "_shoot_run_" in Path(entry["source_file"]).stem}
               for entry in preparation["clips"] if "Unarmed_Jog" in entry["replace"]]
    report = {
        "analysis_completed": True, "visual_inspection_performed": False, "unreal_started": False,
        "scope": "Offline source/persistent sample analysis only; no gameplay or visual quality pass is asserted.",
        "source_rotation_units": "degrees; speeds degrees/second", "position_units": "cm; speeds cm/second",
        "clips": results,
        "unblended_source_seams": [seam("base_stand", "base_idle01"), seam("base_idle01", "base_stand"),
                                   seam("base_jump_loop", "base_fall_loop")],
        "unarmed_direction_mapping": unarmed,
        "adapter_evidence": {"path": str(adapter_path),
            "local_spine_copy_detected": "local[bone] = original_locals[bone]" in adapter,
            "single_idle_template_detected": 'template_path = "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/MM_Rifle_Idle_"' in adapter,
            "risk": "Copying the rifle spine subtree in local space preserves grip but does not preserve its component orientation. Native pelvis rotation and translation propagate into the retained rifle upper body."},
        "fix_recommendations": [
            {"priority": 1, "area": "Unarmed directional upper body",
             "action": "Bake a consistent unarmed upper-body family into the four Siris clips. Use appropriate unarmed directional template poses at matched foot phase; preserve native lower body, rebuild IK helpers. Keep Lyra state machine and selection."},
            {"priority": 1, "area": "Rifle pelvis-to-spine composition",
             "action": "Measure final chest/gun direction in the state-machine harness. For affected clips compute spine_01 local compensation from desired template component rotation against the actual native pelvis parent rotation; retain native pelvis translation and limited motion only where intentional. Rebuild hand helpers and verify weapon aim, not just relative grip."},
            {"priority": 1, "area": "Aerial transitions",
             "action": "Sample outgoing Lyra jump transition, Snowbreak jump/fall loops and incoming Lyra landing at actual switch times. If discontinuous, normalize loop pelvis baseline and align transition endpoints on new Siris clips, with bounded blending using existing Lyra hooks. Do not change capsule motion or invent Distance curves."}],
        "limitations": ["Native rotation magnitudes cannot be assigned directly to Manny after IK retargeting.",
                        "Aerial idle-relative height difference is not itself a bug; compare real outgoing and incoming state poses.",
                        "Source sample hashes identify historical evidence; live asset/state-machine output must be sampled separately.",
                        "No actual Lyra jump-start/landing pose samples are available in these files; no fallback endpoint mismatch is asserted.",
                        "Only existing samples are used; peak velocities between samples may exceed these values."]}
    report["input_files"] = [{"path": path, "sha256": digest} for path, digest in READ_FILES.items()]
    report["input_files_unchanged"] = all(hashlib.sha256(Path(path).read_bytes()).hexdigest() == digest for path, digest in READ_FILES.items())
    if not report["input_files_unchanged"]:
        raise RuntimeError("An input changed while offline analysis was running")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(report, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"report": str(output), "clips": len(results), "inputs": len(READ_FILES), "analysis_completed": True}))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=PROJECT / "Docs/SirisYouyouAnimation/upper-body-quality-review.json")
    main(parser.parse_args().out.resolve())
