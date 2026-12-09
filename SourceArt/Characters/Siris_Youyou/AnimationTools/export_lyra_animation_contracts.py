"""Read-only Lyra layer clip contracts, including actual curve/event timing."""
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import unreal

module_path = Path(__file__).with_name("deploy_snowbreak_animation_layers.py")
spec = importlib.util.spec_from_file_location("siris_contract_deployment", module_path)
deploy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(deploy)
if not unreal.SystemLibrary.get_engine_version().startswith("5.8.2-56702186"):
    raise RuntimeError("Requires UE 5.8.2-56702186")


def optional(obj, prop):
    try:
        result = obj.get_editor_property(prop)
        return result.get_path_name() if isinstance(result, unreal.Object) else str(result)
    except Exception:
        return None


report = {"engine": unreal.SystemLibrary.get_engine_version(), "read_only": True,
          "contracts": {}, "non_sequence_dependencies": [], "changed_files": []}
occurrences = {}
for kind, asset_path in deploy.LAYER_SOURCES.items():
    layer = deploy.load(asset_path, unreal.AnimBlueprint)
    for prop, value in deploy.cdo_reference_properties(layer).items():
        for path in deploy.references(value):
            occurrences.setdefault(path, []).append({"layer": asset_path, "property": prop})
hashes = {}
api = unreal.AnimationLibrary
for path in sorted(occurrences):
    sequence = unreal.load_asset(path)
    if not isinstance(sequence, unreal.AnimSequence):
        report["non_sequence_dependencies"].append({"path": path, "class": sequence.get_class().get_name() if sequence else None})
        continue
    filename = deploy.asset_file(path.split(".")[0])
    hashes[str(filename)] = deploy.sha256(filename)
    contract = deploy.clip_semantics(sequence)
    contract.update({"path": path, "skeleton": sequence.get_editor_property("skeleton").get_path_name(),
        "used_by": occurrences[path], "float_curve_keys": {}, "float_curve_phase_samples_65": {},
        "sync_marker_events": [], "notify_events": [],
        "root_motion_lock": str(api.get_root_motion_lock_type(sequence)),
        "force_root_lock": bool(api.is_root_motion_lock_forced(sequence)),
        "additive_base_pose_type": str(api.get_additive_base_pose_type(sequence)),
        "additive_reference_sequence": optional(sequence, "ref_pose_seq"),
        "additive_reference_frame": optional(sequence, "ref_frame_index"),
        "rate_scale": optional(sequence, "rate_scale")})
    for curve in contract["float_curves"]:
        times, values = api.get_float_keys(sequence, curve)
        if not all(math.isfinite(float(x)) for x in list(times) + list(values)):
            raise RuntimeError("Nonfinite baseline float curve: " + path + " " + curve)
        contract["float_curve_keys"][curve] = {"times": [float(x) for x in times], "values": [float(x) for x in values]}
        contract["float_curve_phase_samples_65"][curve] = [float(api.get_float_value_at_time(sequence, curve, contract["length"] * i / 64)) for i in range(65)]
    for marker in api.get_animation_sync_markers(sequence):
        time = float(marker.get_editor_property("time"))
        contract["sync_marker_events"].append({"name": str(marker.get_editor_property("marker_name")),
            "time_seconds": time, "phase": time / contract["length"] if contract["length"] else 0,
            "serialized": marker.export_text()})
    for event in api.get_animation_notify_events(sequence):
        time = float(api.get_anim_notify_event_trigger_time(event))
        duration = float(api.get_anim_notify_event_duration(event))
        contract["notify_events"].append({"name": optional(event, "notify_name"),
            "time_seconds": time, "phase": time / contract["length"] if contract["length"] else 0,
            "duration_seconds": duration, "track_index": optional(event, "track_index"),
            "notify_object": optional(event, "notify"), "notify_state_class": optional(event, "notify_state_class"),
            "serialized": event.export_text()})
    report["contracts"][path] = contract
report["input_files_sha256"] = hashes
report["changed_files"] = [x for x, digest in hashes.items() if deploy.sha256(Path(x)) != digest]
if report["changed_files"]:
    raise RuntimeError("Read-only export changed baseline assets")
output = Path(unreal.Paths.project_saved_dir()) / "SirisYouyouAnimation/lyra-animation-contracts.json"
output.parent.mkdir(parents=True, exist_ok=True)
output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
print("LYRA_ANIMATION_CONTRACTS_OK sequences=" + str(len(report["contracts"])))
