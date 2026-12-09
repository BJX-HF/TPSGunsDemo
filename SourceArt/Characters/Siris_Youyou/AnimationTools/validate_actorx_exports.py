"""Read-only validation of ActorX PSA files before Blender/Unreal conversion.

Layout source: pinned CUE4Parse ActorXAnim.cs / AnimInfoBinary.cs.
This validates exported data, not character identity or visual fidelity.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct


def cstring(value):
    return value.split(b"\0", 1)[0].decode("utf-8", errors="replace")


def inspect_psa(path):
    data = path.read_bytes()
    chunks = {}
    offset = 0
    while offset < len(data):
        if offset + 32 > len(data):
            raise ValueError(f"Truncated chunk header at {offset}")
        raw_name, version, stride, count = struct.unpack_from("<20siii", data, offset)
        name = cstring(raw_name)
        offset += 32
        if stride < 0 or count < 0 or offset + stride * count > len(data):
            raise ValueError(f"Invalid payload bounds for {name}")
        if name in chunks:
            raise ValueError(f"Duplicate chunk {name}")
        chunks[name] = (stride, count, memoryview(data)[offset:offset + stride * count])
        offset += stride * count
    for required in ("ANIMHEAD", "BONENAMES", "ANIMINFO", "ANIMKEYS"):
        if required not in chunks:
            raise ValueError(f"Missing {required}")
    bone_stride, bone_count, bone_data = chunks["BONENAMES"]
    info_stride, info_count, info_data = chunks["ANIMINFO"]
    key_stride, key_count, key_data = chunks["ANIMKEYS"]
    if bone_stride != 120 or info_stride != 168 or key_stride != 32:
        raise ValueError("Unexpected PSA structure sizes")
    if not bone_count or not info_count or not key_count:
        raise ValueError("Empty animation/bones/keys")
    bones = []
    for i in range(bone_count):
        name = cstring(bytes(bone_data[i * 120:i * 120 + 64]))
        parent = struct.unpack_from("<i", bone_data, i * 120 + 72)[0]
        if not name or not (-1 <= parent < bone_count) or (i > 0 and parent >= i):
            raise ValueError(f"Invalid bone hierarchy: {i} {name} parent={parent}")
        bones.append({"name": name, "parent": parent})
    if len({bone["name"] for bone in bones}) != bone_count:
        raise ValueError("Duplicate bone names")
    sequences = []
    covered_keys = 0
    for i in range(info_count):
        info = struct.unpack_from("<64s64s4i3f3i", info_data, i * 168)
        name, total_bones, fps, first_frame, frames = cstring(info[0]), info[2], info[8], info[10], info[11]
        if total_bones != bone_count or frames <= 0 or first_frame < 0 or not math.isfinite(fps) or fps <= 0:
            raise ValueError(f"Invalid sequence metadata: {name}")
        if (first_frame + frames) * bone_count > key_count:
            raise ValueError(f"Sequence exceeds key buffer: {name}")
        roots = []
        max_quat_error = 0.0
        changed_bones = set()
        first_transforms = []
        for frame in range(frames):
            for bone in range(bone_count):
                key_index = (first_frame + frame) * bone_count + bone
                transform = struct.unpack_from("<8f", key_data, key_index * 32)
                if not all(math.isfinite(value) for value in transform):
                    raise ValueError(f"Nonfinite key: {name} frame={frame} bone={bone}")
                quat_error = abs(sum(value * value for value in transform[3:7]) - 1.0)
                max_quat_error = max(max_quat_error, quat_error)
                if frame == 0:
                    first_transforms.append(transform)
                elif any(abs(a - b) > 1e-5 for a, b in zip(transform[:7], first_transforms[bone][:7])):
                    changed_bones.add(bone)
                if bone == 0:
                    roots.append(transform[:3])
        if max_quat_error > 0.05:
            raise ValueError(f"Invalid quaternion length: {name}, squared error={max_quat_error}")
        covered_keys += frames * bone_count
        sequences.append({
            "name": name, "frames": frames, "fps": fps,
            "sample_span_seconds": (frames - 1) / fps,
            "frame_count_over_rate_seconds": frames / fps,
            "root_first": roots[0], "root_last": roots[-1],
            "root_displacement": [b - a for a, b in zip(roots[0], roots[-1])],
            "root_bounds": [[min(v[axis] for v in roots), max(v[axis] for v in roots)] for axis in range(3)],
            "varying_bone_count": len(changed_bones),
            "max_quaternion_squared_norm_error": max_quat_error,
        })
    if covered_keys != key_count:
        raise ValueError(f"Sequence/key count mismatch: {covered_keys} vs {key_count}")
    scale_summary = {"present": "SCALEKEYS" in chunks}
    if "SCALEKEYS" in chunks:
        stride, count, scales = chunks["SCALEKEYS"]
        if stride != 16 or count != key_count:
            raise ValueError("Scale/key count mismatch")
        nonidentity = 0
        for scale in struct.iter_unpack("<4f", scales):
            if not all(math.isfinite(v) for v in scale):
                raise ValueError("Nonfinite scale key")
            nonidentity += any(abs(v - 1.0) > 1e-5 for v in scale[:3])
        scale_summary["nonidentity_key_count"] = nonidentity
        scale_summary["requires_scale_preserving_conversion"] = bool(nonidentity)
    return {"path": str(path.resolve()), "bytes": len(data),
            "sha256": hashlib.sha256(data).hexdigest(), "bone_count": bone_count,
            "bones": bones, "sequences": sequences, "scale": scale_summary}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    files = sorted(args.input.rglob("*.psa")) if args.input.is_dir() else [args.input]
    report = {"scope": "ActorX structural/numerical validation only", "files": [], "errors": []}
    if not files:
        report["errors"].append({"path": str(args.input), "error": "No PSA files found"})
    for path in files:
        try:
            report["files"].append(inspect_psa(path))
        except Exception as exc:
            report["errors"].append({"path": str(path), "error": str(exc)})
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Validated {len(report['files'])}; errors {len(report['errors'])}; report {args.out}")
    return 1 if report["errors"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
