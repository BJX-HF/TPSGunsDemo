"""Enable provider sampling on owned cycles while keeping output roots locked."""
import importlib.util
import json
from pathlib import Path
import unreal

spec = importlib.util.spec_from_file_location("siris_deploy",Path(__file__).with_name("deploy_snowbreak_animation_layers.py"))
d = importlib.util.module_from_spec(spec)
spec.loader.exec_module(d)
out = d.PROJECT / "Saved/SirisYouyouAnimation"
journal = out / "lyra-preparation-report.json"
mapping_file = out / "snowbreak-deployment-mapping.json"
report = json.loads(journal.read_text(encoding="utf-8"))
mapping = json.loads(mapping_file.read_text(encoding="utf-8"))
applied = json.loads((out / "deployment-result.json").read_text(encoding="utf-8"))
assert applied["success"]
changed = []
for item in report["clips"]:
    entry = item["mapping"]
    if entry["semantic_review"]["role"] != "cycle":
        continue
    entry["semantic_review"]["root_motion_adaptation"] = "Cycles expose inferred velocity to the root-motion provider, with forced output-root locking under MontagesOnly."
    for path in [entry["source"],entry["destination"]]:
        if path == entry["source"] and d.sha256(d.asset_file(path)) != item["sha256"]:
            raise RuntimeError("Owned prepared output changed")
        if path == entry["destination"] and path not in applied["created_assets"]:
            raise RuntimeError("Destination was not created by this deployment")
        seq = d.load(path,unreal.AnimSequence)
        if not unreal.AnimationLibrary.is_root_motion_lock_forced(seq):
            raise RuntimeError("Provider adaptation requires forced root locking")
        if not unreal.AnimationLibrary.is_root_motion_enabled(seq):
            unreal.AnimationLibrary.set_root_motion_enabled(seq,True)
            unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
            assert unreal.EditorAssetLibrary.save_loaded_asset(seq,False)
            changed.append(path)
    prepared = d.load(entry["source"],unreal.AnimSequence)
    item["semantics"] = d.clip_semantics(prepared)
    item["sha256"] = d.sha256(d.asset_file(entry["source"]))
    for m in mapping["mappings"]:
        if m["destination"] == entry["destination"]:
            m["semantic_review"] = entry["semantic_review"]
journal.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding="utf-8")
mapping_file.write_text(json.dumps(mapping,ensure_ascii=False,indent=2),encoding="utf-8")
unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
(out / "cycle-provider-adaptation.json").write_text(json.dumps({"success":True,"changed_assets":changed,
    "reason":"Stock Unarmed left/right sequences disable root motion; new in-place cycles need provider attributes while output root remains forcibly locked."},indent=2),encoding="utf-8")
print("CYCLE_PROVIDER_ADAPTATION_OK changed="+str(len(changed)))
