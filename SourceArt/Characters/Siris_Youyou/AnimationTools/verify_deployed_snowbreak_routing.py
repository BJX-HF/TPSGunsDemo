"""Fresh-process read-only validation of persisted Siris layer selection/data."""
import importlib.util
import json
from pathlib import Path
import unreal

spec = importlib.util.spec_from_file_location("siris_deploy",Path(__file__).with_name("deploy_snowbreak_animation_layers.py"))
d = importlib.util.module_from_spec(spec)
spec.loader.exec_module(d)
out = d.PROJECT / "Saved/SirisYouyouAnimation"
plan = json.loads((out / "deployment-plan.json").read_text(encoding="utf-8"))
manifest = json.loads((out / "snowbreak-deployment-mapping.json").read_text(encoding="utf-8"))
results = {"checks":[],"errors":[],"success":False}
preparation = json.loads((out / "lyra-preparation-input.json").read_text(encoding="utf-8"))
inputs = {x["replace"]:x for x in preparation["clips"]}


def event_records(sequence):
    records = []
    for event in unreal.AnimationLibrary.get_animation_notify_events(sequence):
        notify = event.get_editor_property("notify")
        settings = {}
        if notify and notify.get_class().get_name() == "AnimNotify_LyraContextEffects":
            for prop in ["effect","location_offset","rotation_offset","vfx_properties","audio_properties","attached","socket_name","perform_trace","trace_properties"]:
                value = notify.get_editor_property(prop)
                settings[prop] = value.export_text().casefold() if isinstance(value,unreal.StructBase) else str(value).casefold()
        records.append((str(event.get_editor_property("notify_name")).casefold(),
            notify.get_class().get_path_name() if notify else None,
            round(float(unreal.AnimationLibrary.get_anim_notify_event_trigger_time(event)),5),
            round(float(unreal.AnimationLibrary.get_anim_notify_event_duration(event)),5),settings))
    return sorted(records,key=lambda x:(x[2],x[0]))


def check(condition,description):
    results["checks"].append({"passed":bool(condition),"description":description})
    if not condition:
        results["errors"].append(description)


try:
    replacements = {d.object_path(x["replace"]):d.object_path(x["destination"]) for x in manifest["mappings"]}
    for kind, info in plan["layers"].items():
        original = d.load(info["source"],unreal.AnimBlueprint)
        current = d.load(info["destination"],unreal.AnimBlueprint)
        check("BS_UP_TO_DATE" in str(current.status),"Compiled saved "+info["destination"])
        check(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(original) == unreal.BlueprintEditorLibrary.get_blueprint_parent_class(current),"Parent class preserved: "+kind)
        before = d.cdo_reference_properties(original)
        after = d.cdo_reference_properties(current)
        for name,value in before.items():
            expected = [replacements.get(x,x) for x in d.references(value)]
            check(name in after and d.references(after[name]) == expected,"Exact replacements and unchanged fallback references: "+kind+"."+name)
    tag = unreal.GameplayTag()
    tag.import_text('(TagName="'+d.TAG+'")')
    part = d.load(d.PART,unreal.Blueprint)
    actual_tags = unreal.get_default_object(part.generated_class()).get_editor_property("static_gameplay_tags")
    check(unreal.GameplayTagLibrary.has_tag(actual_tags,tag,True),"Siris static gameplay tag persisted")
    for weapon_path in d.WEAPONS:
        weapon = d.load(weapon_path,unreal.Blueprint)
        cdo = unreal.get_default_object(weapon.generated_class())
        check("BS_UP_TO_DATE" in str(weapon.status),"Compiled weapon selection: "+weapon_path)
        for kind,field in [("rifle","equipped_anim_set"),("unarmed","uneuipped_anim_set")]:
            actual = cdo.get_editor_property(field).copy()
            rules = list(actual.get_editor_property("layer_rules"))
            check(bool(rules),"Layer rule exists: "+weapon_path+" "+kind)
            if rules:
                first = rules[0]
                check(first.get_editor_property("layer").get_path_name() == d.LAYER_DESTINATIONS[kind]+"."+d.LAYER_DESTINATIONS[kind].split("/")[-1]+"_C","First rule selects Siris: "+weapon_path+" "+kind)
                check(unreal.GameplayTagLibrary.has_tag(first.get_editor_property("required_tags"),tag,True),"Rule requires Siris tag: "+weapon_path+" "+kind)
                actual.set_editor_property("layer_rules",rules[1:])
                check(actual.export_text() == plan["weapon_animation_rules_before"][weapon_path][field],"Stock/default selection rules unchanged: "+weapon_path+" "+kind)
    for path in plan["preserved_source_assets"]:
        filename = d.asset_file(path)
        check(d.sha256(filename) == plan["existing_files_sha256"][str(filename.relative_to(d.PROJECT))],"Protected original asset unchanged: "+path)
    contracts = json.loads((out / "lyra-animation-contracts.json").read_text(encoding="utf-8"))
    check(all(d.sha256(Path(path)) == digest for path,digest in contracts["input_files_sha256"].items()),"All 132 original Lyra sequences unchanged")
    for entry in manifest["mappings"]:
        original = d.load(entry["source"],unreal.AnimSequence)
        deployed = d.load(entry["destination"],unreal.AnimSequence)
        old_semantics, new_semantics = d.clip_semantics(original),d.clip_semantics(deployed)
        # Unreal FName identifiers are case-insensitive; duplicated curve data
        # may serialize its display spelling in lowercase without changing lookup.
        for semantics in [old_semantics,new_semantics]:
            for field in ["float_curves","sync_markers","notify_names"]:
                semantics[field] = sorted(x.casefold() for x in semantics[field])
        if old_semantics != new_semantics:
            results.setdefault("semantic_differences",[]).append({"asset":entry["destination"],"prepared":old_semantics,"deployed":new_semantics})
        check(old_semantics == new_semantics,"Persisted copied animation semantics: "+entry["destination"])
        check(unreal.AnimationLibrary.is_root_motion_lock_forced(original) == unreal.AnimationLibrary.is_root_motion_lock_forced(deployed),"Root locking preserved: "+entry["destination"])
        old_events,new_events = event_records(original),event_records(deployed)
        check(old_events == new_events,"Notify timing, object classes and effect settings preserved: "+entry["destination"])
        if entry["semantic_review"]["role"] == "cycle":
            contacts = inputs[entry["replace"]]["contacts"]
            expected = sorted(("an_footplant_"+("left" if c["side"] == "L" else "right"),round(c["time_seconds"],5)) for c in contacts)
            actual = sorted((e[0],e[2]) for e in new_events if e[0].startswith("an_footplant_"))
            check(actual == expected,"Foot events occur at reviewed source contact times: "+entry["destination"])
            markers = sorted((str(m.get_editor_property("marker_name")).casefold(),round(float(m.get_editor_property("time")),5)) for m in unreal.AnimationLibrary.get_animation_sync_markers(deployed))
            expected_markers = sorted((c["side"].casefold(),round(c["sync_time_seconds"],5)) for c in contacts)
            check(markers == expected_markers,"Sync markers preserve source gait phases: "+entry["destination"])
        for curve in unreal.AnimationLibrary.get_animation_curve_names(original,unreal.RawCurveTrackTypes.RCT_FLOAT):
            check(all(abs(unreal.AnimationLibrary.get_float_value_at_time(original,curve,float(original.sequence_length)*i/16)
                -unreal.AnimationLibrary.get_float_value_at_time(deployed,curve,float(deployed.sequence_length)*i/16)) < 1e-5 for i in range(17)),"Curve values preserved: "+entry["destination"]+" "+str(curve))
    results["success"] = not results["errors"]
finally:
    (out / "deployed-routing-verification.json").write_text(json.dumps(results,indent=2,ensure_ascii=False),encoding="utf-8")
if not results["success"]:
    raise RuntimeError("Saved layer routing verification failed")
print("SIRIS_SAVED_ROUTING_OK checks="+str(len(results["checks"])))
