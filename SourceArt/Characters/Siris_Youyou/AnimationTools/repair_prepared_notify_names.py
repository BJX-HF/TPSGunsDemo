"""Repair UE5.8 experimental notify-copy's omitted names on owned outputs."""
import importlib.util
import json
from pathlib import Path
import unreal

spec = importlib.util.spec_from_file_location("siris_deploy",Path(__file__).with_name("deploy_snowbreak_animation_layers.py"))
d = importlib.util.module_from_spec(spec)
spec.loader.exec_module(d)
out = d.PROJECT / "Saved/SirisYouyouAnimation"
journal = out / "lyra-preparation-report.json"
report = json.loads(journal.read_text(encoding="utf-8"))
results = []
for item in report["clips"]:
    if item["mapping"]["semantic_review"]["role"] != "cycle":
        continue
    filename = d.asset_file(item["prepared"])
    if d.sha256(filename) != item["sha256"]:
        raise RuntimeError("Prepared asset modified outside recorded adapter")
    seq = d.load(item["prepared"],unreal.AnimSequence)
    original = d.load(item["replace"],unreal.AnimSequence)
    events = list(unreal.AnimationLibrary.get_animation_notify_events(seq))
    if len(events) != 4:
        raise RuntimeError("Expected one foot plant and effect per foot")
    if not unreal.LyraSirisAnimationEditorLibrary.restore_notify_names_from_source(seq,original):
        raise RuntimeError("Could not restore source event names")
    unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
    assert unreal.EditorAssetLibrary.save_loaded_asset(seq,False)
    item["sha256"] = d.sha256(filename)
    item["semantics"] = d.clip_semantics(seq)
    if set(item["semantics"]["notify_names"]) != {"AN_FootPlant_Left","AN_FootPlant_Right","LyraContextEffects"}:
        raise RuntimeError("Expected notify contract was not restored")
    results.append({"asset":item["prepared"],"notify_names":item["semantics"]["notify_names"],
        "events":[e.export_text() for e in unreal.AnimationLibrary.get_animation_notify_events(seq)]})
    journal.write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding="utf-8")
unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
(out / "notify-name-repair.json").write_text(json.dumps({"success":True,"clips":results},indent=2),encoding="utf-8")
print("NOTIFY_NAMES_REPAIRED count="+str(len(results)))
