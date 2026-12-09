"""Estimate in-place cycle support velocities from saved native/Manny poses.

Pure Python, no Unreal imports/commands, no asset mutation. Ankle positions
infer support; they do not prove physical sole collision or an authored event.
"""
import argparse
import datetime
import hashlib
import json
import math
import re
import statistics
from pathlib import Path


def median(values):
    return statistics.median(values) if values else None


def norm(vector):
    return math.sqrt(sum(x * x for x in vector))


def expected_direction(name):
    if re.search(r"(?:aim_walk|shoot_run)_[flbr]$", name):
        return {"f": (1.0, 0.0), "b": (-1.0, 0.0), "l": (0.0, -1.0), "r": (0.0, 1.0)}[name[-1]]
    if re.search(r"base_(?:run|walk|rush)_loop$", name):
        return (1.0, 0.0)
    return None


def analyze_cycle(sample, mode, direction):
    frame_data = sample["frames"]
    duration = float(sample["duration_seconds"])
    # The exported loop contains a repeated end key. Central differences wrap
    # around the distinct cycle samples, never across a duplicated zero step.
    unique = frame_data[:-1]
    count = len(unique)
    dt = duration / count
    names = ("Bip001-L-Foot", "Bip001-R-Foot") if mode == "native" else ("foot_l", "foot_r")
    endpoint_error = max(norm([frame_data[-1]["bones"][bone]["relative_root_cm"][a]
                               - frame_data[0]["bones"][bone]["relative_root_cm"][a]
                               for a in range(3)]) for bone in names)
    feet = {}
    candidate_vectors = []
    per_foot_speeds = []
    for side, bone in zip(("L", "R"), names):
        points = [f["bones"][bone]["relative_root_cm"] for f in unique]
        velocity = [[(points[(i + 1) % count][a] - points[(i - 1) % count][a]) / (2 * dt)
                     for a in range(3)] for i in range(count)]
        low = min(p[2] for p in points)
        high = max(p[2] for p in points)
        height_band = min(6.0, max(2.5, 0.25 * (high - low)))
        candidates = []
        for i, (point, vel) in enumerate(zip(points, velocity)):
            opposite_speed = -(vel[0] * direction[0] + vel[1] * direction[1])
            perpendicular_speed = abs(vel[0] * direction[1] - vel[1] * direction[0])
            if (point[2] <= low + height_band and abs(vel[2]) <= 30.0
                    and opposite_speed > 10.0
                    and perpendicular_speed <= max(50.0, 0.4 * opposite_speed)):
                candidates.append((i, opposite_speed, (-vel[0], -vel[1])))
        center = median([x[1] for x in candidates])
        mad = median([abs(x[1] - center) for x in candidates]) if candidates else None
        stable = [x for x in candidates if abs(x[1] - center) <= max(15.0, 2.5 * mad)] if candidates else []
        vectors = [x[2] for x in stable]
        speed = median([x[1] for x in stable])
        if vectors:
            candidate_vectors.extend(vectors)
            per_foot_speeds.append(speed)
        projection = [p[0] * direction[0] + p[1] * direction[1] for p in points]
        front = max(range(count), key=projection.__getitem__)
        before, at, after = projection[(front - 1) % count], projection[front], projection[(front + 1) % count]
        denominator = before - 2 * at + after
        correction = max(-0.5, min(0.5, 0.5 * (before - after) / denominator)) if abs(denominator) > 1e-6 else 0.0
        reversal_phase = ((front + correction) / count) % 1.0
        low_entry = None
        for offset in range(count):
            i = (front + offset) % count
            if points[i][2] <= low + height_band and -(velocity[i][0] * direction[0] + velocity[i][1] * direction[1]) > 10.0:
                prev = (i - 1) % count
                crossing = 0.0
                if points[prev][2] > low + height_band and abs(points[prev][2] - points[i][2]) > 1e-6:
                    crossing = (points[prev][2] - low - height_band) / (points[prev][2] - points[i][2])
                    low_entry = ((i - 1 + crossing) / count) % 1.0
                else:
                    low_entry = i / count
                break
        feet[side] = {
            "bone": bone, "min_ankle_height_cm": low, "max_ankle_height_cm": high,
            "height_band_cm": height_band, "stable_sample_count": len(stable),
            "stable_sample_frames": [x[0] for x in stable],
            "stable_support_phases": [x[0] / count for x in stable],
            "projected_support_speed_cm_s": speed,
            "support_speed_mad_cm_s": median([abs(x[1] - speed) for x in stable]) if stable else None,
            "inferred_velocity_reversal_phase": reversal_phase,
            "ankle_height_at_frontmost_above_own_min_cm": points[front][2] - low,
            "suggested_low_support_entry_phase": low_entry,
            "suggested_low_support_entry_seconds": low_entry * duration if low_entry is not None else None,
            "minimum_height_phase": min(range(count), key=lambda i: points[i][2]) / count,
        }
    raw_vector = [median([v[a] for v in candidate_vectors]) for a in range(2)] if candidate_vectors else None
    projected = sum(raw_vector[a] * direction[a] for a in range(2)) if raw_vector else None
    recommended = [direction[0] * projected, direction[1] * projected, 0.0] if raw_vector else None
    speeds = [v[0] * direction[0] + v[1] * direction[1] for v in candidate_vectors]
    pooled_mad = median([abs(s - projected) for s in speeds]) if projected is not None else None
    foot_agreement = abs(per_foot_speeds[0] - per_foot_speeds[1]) / max(per_foot_speeds) if len(per_foot_speeds) == 2 else None
    height_asymmetry = abs(feet["L"]["min_ankle_height_cm"] - feet["R"]["min_ankle_height_cm"])
    confidence = "medium"
    if min(v["stable_sample_count"] for v in feet.values()) < 2:
        confidence = "low"
    elif pooled_mad / projected < 0.15 and foot_agreement is not None and foot_agreement < 0.15:
        confidence = "high_for_kinematic_speed_only"
    return {
        "asset": sample["asset"], "duration_seconds": duration, "unique_cycle_samples": count,
        "sample_interval_seconds": dt, "expected_direction_component_space": list(direction),
        "repeated_foot_endpoint_max_error_cm": endpoint_error,
        "feet": feet, "raw_robust_root_velocity_cm_s": [*raw_vector, 0.0] if raw_vector else None,
        "recommended_axis_projected_root_velocity_cm_s": recommended,
        "recommended_cycle_root_delta_cm": [v * duration for v in recommended] if recommended else None,
        "support_speed_mad_cm_s": pooled_mad, "left_right_speed_relative_difference": foot_agreement,
        "minimum_ankle_height_asymmetry_cm": height_asymmetry,
        "kinematic_speed_confidence": confidence,
        "root_motion_speed_calibration_required": (confidence == "low" or foot_agreement is None
                                                   or foot_agreement >= 0.15),
        "retarget_height_review_required": mode == "manny" and height_asymmetry > 5.0,
        "event_confidence": "inferred_from_ankles_only; validate sole/toe contact before final notify authoring",
    }


def analyze_file(path):
    raw = path.read_bytes()
    data = json.loads(raw.decode("utf-8-sig"))
    direction = expected_direction(path.stem)
    result = {"sample_file": str(path.resolve()), "sample_sha256": hashlib.sha256(raw).hexdigest(),
              "cycle_eligible": direction is not None,
              "manny_asset": data["manny"]["asset"],
              "retarget_version": "ContactV2" if "/ContactV2/" in data["manny"]["asset"] else "original_v1"}
    if direction:
        result["modes"] = {mode: analyze_cycle(data[mode], mode, direction) for mode in ("native", "manny")}
    else:
        result["reason"] = "Idle/jump/start/stop/fall is not a supported steady planar loop; do not invent Distance or linear travel."
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--samples", required=True, type=Path)
    parser.add_argument("--out", required=True, type=Path)
    parser.add_argument("--require-version", help="Refuse to publish a mixture of old/new retarget samples")
    parser.add_argument("--expected-clips", type=int)
    args = parser.parse_args()
    clips = [analyze_file(p) for p in sorted(args.samples.glob("*.json"))]
    if args.expected_clips is not None and len(clips) != args.expected_clips:
        raise SystemExit(f"Expected {args.expected_clips} pose files; found {len(clips)}. Output not overwritten.")
    versions = sorted(set(x["retarget_version"] for x in clips))
    if args.require_version and versions != [args.require_version]:
        raise SystemExit(f"Expected only {args.require_version}; found {versions}. Output not overwritten.")
    output = {"read_only": True, "generated_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
              "retarget_versions": versions, "mixed_versions": len(versions) > 1,
              "method": "Low-ankle-height, opposing planar velocity, vertical speed <=30cm/s, robust median/MAD; original root-relative samples; repeated loop endpoint excluded.",
              "assumptions": ["Input pose units are cm and sample times are seconds.",
                              "A planted foot has near-zero world velocity, so root velocity approximates negative root-relative foot velocity.",
                              "Ankle heights do not prove sole-ground collision.",
                              "Axis projection suppresses incidental lateral gait sway; raw vector is retained.",
                              "Speed is inferred, not an authored root-motion or Distance curve."],
              "clips": clips}
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(output, ensure_ascii=False, indent=2), encoding="utf-8")
    for clip in output["clips"]:
        if clip["cycle_eligible"]:
            value = clip["modes"]["manny"]
            print(Path(clip["sample_file"]).stem, value["recommended_axis_projected_root_velocity_cm_s"],
                  {k: round(v["suggested_low_support_entry_phase"], 4) if v["suggested_low_support_entry_phase"] is not None else None for k, v in value["feet"].items()},
                  value["kinematic_speed_confidence"], "foot_height_gap", round(value["minimum_ankle_height_asymmetry_cm"], 3))


if __name__ == "__main__":
    main()
