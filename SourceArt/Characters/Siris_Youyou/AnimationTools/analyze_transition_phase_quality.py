"""Read-only comparison of Lyra/new gait sync semantics and support candidates.

Uses saved pose samples only. Candidate markers are proposals, never asset edits.
The original Lyra marker/contact lag is a timing reference, not ground truth for
the imported gait; candidates must independently satisfy sampled ankle support.
"""
import argparse
import hashlib
import json
import math
import statistics
from pathlib import Path

PROJECT = Path(__file__).resolve().parents[4]


def load(path, inputs):
    raw = path.read_bytes()
    inputs[str(path)] = hashlib.sha256(raw).hexdigest()
    return json.loads(raw.decode("utf-8-sig"))


def circular_delta(a, b):
    return (a - b + 0.5) % 1.0 - 0.5


def original_phase_reference(contract, side):
    length = contract["length"]
    markers = sorted(x["time_seconds"] for x in contract["sync_marker_events"] if x["name"] == side)
    plants = [x["time_seconds"] for x in contract["notify_events"] if x["name"] == "AN_FootPlant_" + {"L": "Left", "R": "Right"}[side]]
    if not markers or not plants:
        raise ValueError("Original locomotion lacks required markers or foot plants")
    periods = [(markers[(i + 1) % len(markers)] - time) % length for i, time in enumerate(markers)]
    period = statistics.median([x for x in periods if x > 1e-5] or [length])
    # Match each marker to its preceding same-foot plant, including wraparound.
    delays = [min((time - plant) % length for plant in plants) for time in markers]
    return {"same_foot_period_seconds": period,
            "marker_after_footplant_seconds": delays,
            "median_marker_after_footplant_cycle_phase": statistics.median(delays) / period}


def foot_sampler(sample, side, direction, calibrated_speed):
    bone = {"L": "foot_l", "R": "foot_r"}[side]
    frames = sample["frames"]
    points = [f["bones"][bone]["relative_root_cm"] for f in frames[:-1]]
    count, length = len(points), sample["duration_seconds"]
    dt = length / count
    velocities = [[(points[(i + 1) % count][a] - points[(i - 1) % count][a]) / (2 * dt)
                   for a in range(3)] for i in range(count)]
    minimum, maximum = min(p[2] for p in points), max(p[2] for p in points)
    band = min(6.0, max(2.5, 0.25 * (maximum - minimum)))

    def measure(phase):
        index = (phase % 1.0) * count
        left, alpha = int(index), index % 1.0
        point = [points[left % count][a] * (1-alpha) + points[(left+1) % count][a] * alpha for a in range(3)]
        velocity = [velocities[left % count][a] * (1-alpha) + velocities[(left+1) % count][a] * alpha for a in range(3)]
        speed = -sum(velocity[a] * direction[a] for a in range(2))
        transverse = abs(velocity[0] * direction[1] - velocity[1] * direction[0])
        height = point[2] - minimum
        support = height <= band and abs(velocity[2]) <= 30 and speed > 10 and transverse <= max(50, 0.4 * speed)
        return {"phase": phase % 1.0, "time_seconds": (phase % 1.0) * length,
                "ankle_height_above_min_cm": height, "support_height_band_cm": band,
                "ankle_vertical_speed_cm_s": velocity[2], "opposing_foot_speed_cm_s": speed,
                "transverse_foot_speed_cm_s": transverse,
                "calibrated_root_speed_cm_s": calibrated_speed,
                "estimated_axis_slip_cm_s": calibrated_speed-speed,
                "sampled_support_predicate": support}

    return measure, count, dt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--out", type=Path, default=PROJECT / "Docs/SirisYouyouAnimation/transition-phase-review.json")
    args = parser.parse_args()
    saved = PROJECT / "Saved/SirisYouyouAnimation"
    inputs = {}
    contracts = load(saved / "lyra-animation-contracts.json", inputs)["contracts"]
    preparation = load(saved / "lyra-preparation-input.json", inputs)
    support = load(PROJECT / "Docs/SirisYouyouAnimation/foot-support-estimates.json", inputs)
    support_by_asset = {c["modes"]["manny"]["asset"]: c for c in support["clips"] if c["cycle_eligible"]}
    original_references = []
    for entry in preparation["clips"]:
        if entry["role"] == "cycle":
            old = contracts[entry["replace"] + "." + entry["replace"].split("/")[-1]]
            original_references.extend(original_phase_reference(old, side)["median_marker_after_footplant_cycle_phase"] for side in ("L", "R"))
    # A shared imported gait needs the same semantics across Rifle/Unarmed.
    # Keep each original lag for inspection but do not independently retime
    # identical source motions to slightly different historical weapon clips.
    common_lag = statistics.median(original_references)
    results = []
    for entry in preparation["clips"]:
        if entry["role"] != "cycle":
            continue
        old = contracts[entry["replace"] + "." + entry["replace"].split("/")[-1]]
        evidence = support_by_asset[entry["source"]]
        sample_path = Path(evidence["sample_file"])
        sample = load(sample_path, inputs)["manny"]
        if inputs[str(sample_path)] != evidence["sample_sha256"]:
            raise ValueError("Pose samples no longer match support evidence")
        direction = evidence["modes"]["manny"]["expected_direction_component_space"]
        speed = math.sqrt(sum(x*x for x in entry["root_velocity_cm_s"]))
        item = {"replace": entry["replace"], "source": entry["source"],
                "duration_seconds": sample["duration_seconds"], "feet": {}}
        for contact in entry["contacts"]:
            side = contact["side"]
            measure, count, dt = foot_sampler(sample, side, direction, speed)
            original = original_phase_reference(old, side)
            plant_phase = contact["time_seconds"] / sample["duration_seconds"]
            current_phase = contact["sync_time_seconds"] / sample["duration_seconds"]
            desired = (plant_phase + common_lag) % 1.0
            # Choose only an actually sampled support frame. This avoids claiming
            # that a dense interpolated search creates evidence beyond 30 Hz.
            valid = [measure(i/count) for i in range(count) if measure(i/count)["sampled_support_predicate"]]
            candidate = min(valid, key=lambda x: abs(circular_delta(x["phase"], desired))) if valid else None
            item["feet"][side] = {"original_lyra": original,
                "source_unique_sample_count": count, "source_sample_interval_seconds": dt,
                "current_marker_minus_inferred_plant_seconds": circular_delta(current_phase, plant_phase) * sample["duration_seconds"],
                "inferred_plant": measure(plant_phase), "current_marker": measure(current_phase),
                "lag_only_proposal": measure(desired), "support_constrained_candidate": candidate,
                "candidate_available": candidate is not None,
                "candidate_selection": "Nearest sampled ankle-support frame to shared median original marker-after-plant phase reference; no asset applied."}
        results.append(item)
    all_feet = [f for x in results for f in x["feet"].values()]
    report = {"analysis_completed": True, "assets_modified": False,
        "scope": "Saved-sample analysis, not actual runtime transition or visual acceptance",
        "method": "Circular centered velocities, low ankle height, abs(vz)<=30cm/s, opposing speed>10cm/s, limited transverse speed; same gates as support audit.",
        "limitations": ["Only 30Hz source samples; interpolated current-marker measurements are approximate.",
            "Ankle support does not establish toe/sole contact or collision.",
            "Original Lyra pose samples unavailable here; notify-to-marker lag is a semantic clue, not proof of exact old foot phase.",
            "Candidate markers need actual Lyra state-machine evaluation, turn/start/stop tests and stride-warping validation before application.",
            "Large estimated slip residual cannot be repaired by marker timing alone; root speed/retarget gait needs separate calibration."],
        "summary": {"clips": len(results), "feet": len(all_feet),
            "shared_original_marker_after_plant_cycle_phase": common_lag,
            "current_markers_meeting_sampled_support": sum(f["current_marker"]["sampled_support_predicate"] for f in all_feet),
            "lag_only_proposals_meeting_sampled_support": sum(f["lag_only_proposal"]["sampled_support_predicate"] for f in all_feet),
            "support_constrained_candidates": sum(f["candidate_available"] for f in all_feet)},
        "input_sha256": inputs, "clips": results}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, ensure_ascii=False, indent=2)+"\n", encoding="utf-8")
    print(json.dumps(report["summary"], ensure_ascii=False))
    for item in results:
        print(item["replace"].split("/")[-1], [(s, round(f["current_marker"]["ankle_height_above_min_cm"], 2),
              round(f["support_constrained_candidate"]["phase"], 3) if f["candidate_available"] else None)
              for s, f in item["feet"].items()])


if __name__ == "__main__":
    main()
