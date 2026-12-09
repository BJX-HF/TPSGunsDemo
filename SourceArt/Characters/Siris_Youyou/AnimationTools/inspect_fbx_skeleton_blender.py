"""Inspect an FBX in a disposable Blender process; never exports or saves scenes.

blender --background --factory-startup --python inspect_fbx_skeleton_blender.py
  -- --input source.fbx --output inspection.json [--project-audit audit.json]
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import sys

import bpy


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--input", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--project-audit", type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:])
    filename = args.input.resolve(strict=True)
    if filename.suffix.lower() != ".fbx":
        raise ValueError("Expected .fbx input")
    if filename == args.output.resolve():
        raise ValueError("Output may not overwrite input")
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.ops.import_scene.fbx(filepath=str(filename), use_image_search=False,
                             automatic_bone_orientation=False, ignore_leaf_bones=False,
                             use_prepost_rot=True, use_anim=True)
    report = {"input": str(filename), "sha256": hashlib.sha256(filename.read_bytes()).hexdigest(),
              "blender_version": bpy.app.version_string, "scene_unit_scale": bpy.context.scene.unit_settings.scale_length,
              "fps": bpy.context.scene.render.fps / bpy.context.scene.render.fps_base,
              "armatures": [], "actions": [], "errors": []}
    for obj in bpy.data.objects:
        if obj.type != "ARMATURE":
            continue
        entry = {"name": obj.name, "object_scale": list(obj.scale),
                 "matrix_world": [list(row) for row in obj.matrix_world], "bones": []}
        for bone in obj.data.bones:
            local = bone.parent.matrix_local.inverted() @ bone.matrix_local if bone.parent else bone.matrix_local
            values = [float(x) for row in local for x in row]
            if not all(math.isfinite(x) for x in values):
                report["errors"].append("Nonfinite bone matrix: " + bone.name)
            entry["bones"].append({"name": bone.name, "parent": bone.parent.name if bone.parent else None,
                "use_deform": bone.use_deform, "length": bone.length,
                "head_armature_space": list(bone.head_local), "tail_armature_space": list(bone.tail_local),
                "local_matrix": [list(row) for row in local], "local_scale": list(local.to_scale())})
        entry["bone_count"] = len(entry["bones"])
        entry["roots"] = [b["name"] for b in entry["bones"] if b["parent"] is None]
        report["armatures"].append(entry)
    for action in bpy.data.actions:
        entry = {"name": action.name, "frame_range": list(action.frame_range),
                 "fcurve_count": len(action.fcurves), "bone_tracks": []}
        for curve in action.fcurves:
            if curve.data_path.startswith('pose.bones["'):
                # JSON string decoding handles escaped Unicode/quotes in Blender paths.
                encoded = curve.data_path[len("pose.bones["):].split("]", 1)[0]
                name = json.loads(encoded)
                if name not in entry["bone_tracks"]:
                    entry["bone_tracks"].append(name)
            for point in curve.keyframe_points:
                if not all(math.isfinite(float(x)) for x in point.co):
                    report["errors"].append("Nonfinite animation key: " + action.name)
        report["actions"].append(entry)
    if not report["armatures"]:
        report["errors"].append("FBX contains no armature")
    if args.project_audit:
        baseline = json.loads(args.project_audit.read_text(encoding="utf-8"))
        report["name_hierarchy_comparison_only"] = []
        for armature in report["armatures"]:
            source = {b["name"]: b["parent"] for b in armature["bones"]}
            for mesh, target in baseline["meshes"].items():
                destination = {b["name"]: None if b["parent"] == "None" else b["parent"] for b in target["bones"]}
                shared = sorted(set(source) & set(destination))
                report["name_hierarchy_comparison_only"].append({"armature": armature["name"], "project_mesh": mesh,
                    "shared_names": shared, "source_only_names": sorted(set(source) - set(destination)),
                    "project_only_names": sorted(set(destination) - set(source)),
                    "parent_mismatches": [{"bone": name, "source_parent": source[name], "project_parent": destination[name]}
                                          for name in shared if source[name] != destination[name]],
                    "note": "Name/hierarchy comparison alone does not establish compatible reference poses, units, axes or animation semantics."})
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    if report["errors"]:
        raise RuntimeError("FBX inspection failed; see " + str(args.output))
    print("FBX_SKELETON_INSPECTION_OK " + str(args.output))


if __name__ == "__main__":
    main()
