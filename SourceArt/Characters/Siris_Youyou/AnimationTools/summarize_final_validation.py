"""Consolidate actual successful results; reject stale asset snapshots."""
import hashlib
import json
from pathlib import Path

project = Path(__file__).resolve().parents[4]
out = project / "Saved/SirisYouyouAnimation"
names = ["lyra-preparation-report.json","deployment-result.json","deployed-routing-verification.json",
    "deployed-pose-verification.json","post-root-adaptation-pose-verification.json",
    "cycle-provider-adaptation.json","final-original-asset-integrity.json"]
result = {"success":False,"errors":[],"reports":{},"visual_inspection_performed":False}
reports = {}
for name in names:
    filename = out / name
    report = json.loads(filename.read_text(encoding="utf-8"))
    reports[name] = report
    result["reports"][name] = {"sha256":hashlib.sha256(filename.read_bytes()).hexdigest(),"success":report.get("success")}
    if report.get("success") is not True or report.get("errors"):
        result["errors"].append("Unsuccessful report: "+name)
poses = reports["deployed-pose-verification.json"]["clips"]
supplement = reports["post-root-adaptation-pose-verification.json"]["clips"]
if len(poses) != 17 or len(supplement) != 2:
    result["errors"].append("Expected 17 full deployed pose checks and 2 post-metadata-update checks")
hashes = {}
for name in ["deployed-pose-verification.json","post-root-adaptation-pose-verification.json"]:
    for item in reports[name]["unchanged_asset_files"]:
        hashes[item["path"]] = item["sha256"]
for path,expected in hashes.items():
    if hashlib.sha256(Path(path).read_bytes()).hexdigest() != expected:
        result["errors"].append("Validated asset changed after its final check: "+path)
runtime_path = project / "Saved/SirisSnowbreakRuntimeValidation.txt"
runtime = runtime_path.read_text(encoding="utf-8-sig")
counts = {"passed_assertions":sum(line.startswith("PASS ") for line in runtime.splitlines()),
    "finite_mesh_sequences":runtime.count("PASS Finite, noncollapsed target bones:"),
    "skin_sequences":runtime.count("PASS Skinned mesh "),
    "root_attribute_sequences":runtime.count("PASS Root-motion attributes match source track including loop seam"),
    "locked_root_sequences":runtime.count("PASS MontagesOnly sequence output root stays locked:")}
if "Failures=0" not in runtime or "FAIL " in runtime or counts["finite_mesh_sequences"] != 17 or counts["skin_sequences"] != 17 or counts["root_attribute_sequences"] != 8 or counts["locked_root_sequences"] != 8:
    result["errors"].append("Runtime assertions or coverage incomplete")
build = (out / "final-runtime-build.stdout.txt").read_text(encoding="utf-8-sig")
if "Result: Succeeded" not in build:
    result["errors"].append("Missing successful final UE build")
mapping = json.loads((out / "snowbreak-deployment-mapping.json").read_text(encoding="utf-8"))
# Derive the version from the input evidence, including historical 5.8 reports.
# A migrated tool must not relabel older validations as checks run on UE 5.9.
engine_versions = sorted({report["engine"] for report in reports.values()
    if isinstance(report.get("engine"), str) and report["engine"]})
if len(engine_versions) != 1:
    result["errors"].append("Expected one engine version across input evidence; got: " + repr(engine_versions))
result["engine_versions_in_evidence"] = engine_versions
engine_version = engine_versions[0] if len(engine_versions) == 1 else None
result.update({"engine":engine_version,"runtime":counts,
    "runtime_report_sha256":hashlib.sha256(runtime_path.read_bytes()).hexdigest(),
    "deployed_slots":len(mapping["mappings"]),"distinct_native_sources":len({x["original_game_asset"] for x in mapping["mappings"]}),
    "final_snapshot_asset_hashes_checked":len(hashes),"routing_assertions":len(reports["deployed-routing-verification.json"]["checks"]),
    "pose_scope":"17 complete deployed pose checks, followed by 2 targeted checks after enabling root attributes on those new copies; other poses unchanged.",
    "fallbacks":"Crouch, start/stop/pivot/turn, ground jump transitions, rifle/AK47 fire/reload/equip and AimOffsets retain original Lyra behavior.",
    "limitations":"Foot phases and root velocities inferred from ankle motion; no visual sole-ground inspection. Rifle upper-body retains original weapon grip. Six additive bases unresolved; raw deltas preserved."})
result["success"] = not result["errors"]
(out / "final-validation-summary.json").write_text(json.dumps(result,ensure_ascii=False,indent=2),encoding="utf-8")
print(json.dumps(result,ensure_ascii=False,indent=2))
if not result["success"]:
    raise SystemExit(1)
