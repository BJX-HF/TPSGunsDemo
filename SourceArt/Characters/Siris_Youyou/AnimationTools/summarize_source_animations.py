"""Build an auditable animation manifest from CUE4Parse properties exports.

Only AnimSequence exports are counted. No identity or Lyra state mapping is
inferred from filenames. Companion exports are reported, not assumed valid.
"""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def build_manifest(root):
    clips = {}
    errors = []
    for path in sorted(root.rglob("*.uasset.json")):
        try:
            exports = json.loads(path.read_text(encoding="utf-8-sig"))
            if not isinstance(exports, list):
                raise ValueError("Expected an export array")
            for export in exports:
                if export.get("Type") != "AnimSequence":
                    continue
                props = export.get("Properties", {})
                package, name = export.get("Package"), export.get("Name")
                identity = f"{package}.{name}"
                frames, length = props.get("NumFrames"), props.get("SequenceLength")
                companions = []
                for extension in (".ueanim", ".psa"):
                    candidate = path.with_name(name + extension)
                    if candidate.is_file():
                        companions.append({"path": str(candidate.resolve()),
                                           "bytes": candidate.stat().st_size,
                                           "sha256": sha256(candidate)})
                clip = {
                    "source_object": identity, "name": name,
                    "properties_json": str(path.resolve()),
                    "properties_sha256": sha256(path),
                    "frames": frames, "sequence_length_seconds": length,
                    "sample_rate_from_intervals": ((frames - 1) / length
                        if isinstance(frames, int) and isinstance(length, (float, int)) and length > 0 else None),
                    "animated_bone_track_count": len(props.get("TrackToSkeletonMapTable", [])),
                    "skeleton": props.get("Skeleton"),
                    "additive_type_serialized": props.get("AdditiveAnimType"),
                    "additive_base_serialized": props.get("RefPoseSeq"),
                    "root_motion_enabled_serialized": props.get("bEnableRootMotion"),
                    "root_lock_serialized": props.get("RootMotionRootLock"),
                    "notifies": props.get("Notifies", []),
                    "authored_sync_markers": props.get("AuthoredSyncMarkers", []),
                    "exports": companions,
                }
                if identity in clips:
                    errors.append({"path": str(path), "error": f"Duplicate source object {identity}"})
                else:
                    clips[identity] = clip
        except Exception as exc:
            errors.append({"path": str(path), "error": str(exc)})
    ordered = [clips[key] for key in sorted(clips)]
    skeleton_counts = Counter((clip["skeleton"] or {}).get("ObjectPath", "unknown") for clip in ordered)
    return {
        "scope": "Source metadata and output file integrity; not character identity or retarget fidelity",
        "null_semantics": "Serialized property absent/unknown; do not infer a non-default Unreal property value",
        "root": str(root.resolve()), "animation_count": len(ordered),
        "with_companion_export": sum(bool(clip["exports"]) for clip in ordered),
        "skeleton_counts": dict(sorted(skeleton_counts.items())),
        "animations": ordered, "errors": errors,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("--out", required=True, type=Path)
    args = parser.parse_args()
    report = build_manifest(args.input)
    if not report["animation_count"]:
        report["errors"].append({"error": "No source AnimSequence exports found"})
    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"Animations {report['animation_count']}; with exports {report['with_companion_export']}; errors {len(report['errors'])}")
    return 1 if report["errors"] else 0


if __name__ == "__main__":
    raise SystemExit(main())
