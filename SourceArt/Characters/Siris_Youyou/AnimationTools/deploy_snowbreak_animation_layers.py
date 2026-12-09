"""Prepare/apply Siris-only Lyra layer overrides from an explicit clip manifest.

UE 5.9.0 commandlet switches:
  -SirisMapping=<absolute JSON> [-SirisMode=plan|apply]
Default plan is read-only. Apply is intentionally never inferred. No import,
retarget, tag registration, metadata fabrication or global consolidation occurs.
"""
import hashlib
import json
import math
from pathlib import Path
import re
import shutil
from datetime import datetime, timezone
import uuid

import unreal


BASE = "/Game/Characters/Siris_Youyou"
DESTINATION_ANIMS = BASE + "/Animations/SnowbreakManny/"
TAG = "Cosmetic.AnimationStyle.SirisYouyou"
PART = BASE + "/Blueprints/B_Siris_CharacterPart"
LAYER_SOURCES = {
    "rifle": "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers",
    "unarmed": "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/ABP_UnarmedAnimLayers",
}
LAYER_DESTINATIONS = {"rifle": BASE + "/Animations/SnowbreakLayers/ABP_Siris_Rifle",
                      "unarmed": BASE + "/Animations/SnowbreakLayers/ABP_Siris_Unarmed"}
WEAPONS = ["/ShooterCore/Weapons/Rifle/B_WeaponInstance_ak47",
           "/ShooterCore/Weapons/Rifle/B_WeaponInstance_Rifle"]
PROJECT = Path(unreal.Paths.project_dir()).resolve()
REPORT_DIR = PROJECT / "Saved/SirisYouyouAnimation"
PACKAGE_PATTERN = re.compile(r"^/(?:Game|ShooterCore)/(?:[A-Za-z0-9_]+/)*[A-Za-z0-9_]+$")
ANIMATION_PATH = re.compile(r"'(/(?:Game|ShooterCore)/[^'\"\s]+\.[^'\"\s]+)'")


def package(obj):
    return obj.get_path_name().split(".", 1)[0]


def object_path(package_path):
    return package_path + "." + package_path.rsplit("/", 1)[-1]


def require_path(value, prefix=None):
    if not isinstance(value, str) or not PACKAGE_PATTERN.fullmatch(value):
        raise ValueError("Expected a canonical /Game or /ShooterCore package path: " + repr(value))
    if prefix and not value.startswith(prefix):
        raise ValueError("Path must be inside " + prefix + ": " + value)
    return value


def asset_file(package_path):
    require_path(package_path)
    if package_path.startswith("/Game/"):
        result = PROJECT / "Content" / (package_path[len("/Game/"):] + ".uasset")
    else:
        result = PROJECT / "Plugins/GameFeatures/ShooterCore/Content" / (package_path[len("/ShooterCore/"):] + ".uasset")
    result = result.resolve()
    if not result.is_relative_to(PROJECT):
        raise ValueError("Asset file escaped project root")
    return result


def load(package_path, cls):
    require_path(package_path)
    result = unreal.load_asset(package_path)
    if not isinstance(result, cls):
        raise ValueError("Missing asset or wrong type: " + package_path + " expected " + cls.__name__)
    return result


def sha256(filename):
    with filename.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def property_names(blueprint):
    # UE returns fully qualified inherited property names separated by dots.
    return sorted({str(x).rsplit(".", 1)[-1].rsplit(":", 1)[-1]
                   for x in unreal.BlueprintEditorLibrary.list_member_variable_names(blueprint, True)})


def references(value):
    if isinstance(value, unreal.AnimationAsset):
        return [value.get_path_name()]
    if isinstance(value, unreal.StructBase):
        return ANIMATION_PATH.findall(value.export_text())
    if isinstance(value, (unreal.Array, list, tuple)):
        return [path for item in value for path in references(item)]
    return []


def replace_value(value, replacements):
    """Return a detached value; never edits the source CDO or source struct."""
    if isinstance(value, unreal.AnimationAsset):
        return replacements.get(value.get_path_name(), value)
    if isinstance(value, unreal.StructBase):
        exported = value.export_text()
        changed = ANIMATION_PATH.sub(
            lambda match: "'" + replacements[match.group(1)].get_path_name() + "'"
            if match.group(1) in replacements else match.group(0), exported)
        if changed == exported:
            return value
        copied = value.copy()
        copied.import_text(changed)
        # ImportText can clear unresolved references; reject this before assignment.
        expected = [replacements[x].get_path_name() if x in replacements else x for x in references(value)]
        if references(copied) != expected:
            raise RuntimeError("Struct reference roundtrip changed unexpected fields")
        return copied
    if isinstance(value, (unreal.Array, list, tuple)):
        return [replace_value(x, replacements) for x in value]
    return value


def cdo_reference_properties(blueprint):
    cdo = unreal.get_default_object(blueprint.generated_class())
    result = {}
    for name in property_names(blueprint):
        try:
            value = cdo.get_editor_property(name)
        except Exception:
            continue
        if references(value):
            result[name] = value
    return result


def clip_semantics(sequence):
    api = unreal.AnimationLibrary
    return {"length": float(sequence.get_editor_property("sequence_length")),
            "additive": str(api.get_additive_animation_type(sequence)),
            "root_motion": bool(api.is_root_motion_enabled(sequence)),
            "float_curves": sorted(str(x) for x in api.get_animation_curve_names(sequence, unreal.RawCurveTrackTypes.RCT_FLOAT)),
            "sync_markers": sorted({str(x.get_editor_property("marker_name")) for x in api.get_animation_sync_markers(sequence)}),
            "notify_names": sorted(str(x) for x in api.get_animation_notify_event_names(sequence))}


def infer_role(original):
    name = original.rsplit("/", 1)[-1].lower()
    tokens = set(name.split("_"))
    for token, role in [("reload", "reload"), ("fire", "fire"), ("equip", "equip"),
                        ("melee", "melee"), ("additive", "additive"), ("pivot", "pivot"),
                        ("turn", "turn"), ("jump", "jump"), ("start", "start"),
                        ("stop", "stop"), ("entry", "transition"), ("exit", "transition")]:
        if token in tokens or (token == "turn" and any(x.startswith("turn") for x in tokens)):
            return role
    if "idle" in name:
        return "aim" if "ads" in name else "idle"
    if "jog" in name or "walk" in name:
        return "cycle"
    return "unsupported"


def validate_clip(entry, skeleton):
    for field in ["replace", "source", "destination"]:
        require_path(entry.get(field), DESTINATION_ANIMS if field == "destination" else None)
    if entry["source"] == entry["replace"]:
        raise ValueError("Native replacement source must differ from original Lyra asset")
    if unreal.EditorAssetLibrary.does_asset_exist(entry["destination"]) or asset_file(entry["destination"]).exists():
        raise ValueError("Destination already exists; refusing overwrite: " + entry["destination"])
    original = load(entry["replace"], unreal.AnimSequence)
    source = load(entry["source"], unreal.AnimSequence)
    for obj in [original, source]:
        if obj.get_editor_property("skeleton") != skeleton:
            raise ValueError("Requires the exact Manny Skeleton asset: " + obj.get_path_name())
    review = entry.get("semantic_review", {})
    role = infer_role(entry["replace"])
    if role in {"unsupported", "fire", "reload", "equip", "melee", "additive"}:
        raise ValueError("This layer deployment cannot replace action/additive semantics: " + entry["replace"])
    if review.get("role") != role or review.get("reviewed") is not True or not review.get("evidence"):
        raise ValueError("Explicit semantic_review with matching role, reviewed=true and evidence is required")
    if review.get("source_weapon") not in {"none", "pistol", "rifle", "wingboard"}:
        raise ValueError("semantic_review.source_weapon must describe the native clip")
    if not entry.get("original_game_asset") or not re.fullmatch(r"[0-9a-fA-F]{64}", entry.get("source_file_sha256", "")):
        raise ValueError("Original game asset identity and source SHA256 are required")
    source_file = Path(entry.get("source_file", ""))
    if not source_file.is_absolute() or not source_file.is_file() or source_file.suffix.lower() not in {".fbx", ".psa", ".ueanim", ".uasset"}:
        raise ValueError("source_file must name an existing absolute exported clip path")
    if sha256(source_file) != entry["source_file_sha256"].lower():
        raise ValueError("Exported source clip SHA256 does not match its manifest")
    old_data, source_data = clip_semantics(original), clip_semantics(source)
    if not math.isfinite(source_data["length"]) or source_data["length"] <= 0:
        raise ValueError("Replacement source has invalid duration")
    if old_data["additive"] != source_data["additive"] or "AAT_NONE" not in old_data["additive"]:
        raise ValueError("Additive source/base-pose adaptation is not implemented; retain original fallback")
    if old_data["root_motion"] != source_data["root_motion"]:
        if not (role == "cycle" and source_data["root_motion"] and unreal.AnimationLibrary.is_root_motion_lock_forced(source)
                and review.get("root_motion_adaptation")):
            raise ValueError("Root-motion modes differ without an explicit locked cycle/provider adaptation")
    for kind in ["float_curves", "sync_markers", "notify_names"]:
        missing = {x.casefold() for x in old_data[kind]} - {x.casefold() for x in source_data[kind]}
        if missing:
            raise ValueError("Replacement is missing Lyra " + kind + ": " + ", ".join(sorted(missing)))
    # Timing/weapon fit cannot be inferred from track names. Keep an explicit review.
    if review.get("timing_and_markers_reviewed") is not True:
        raise ValueError("Imported clip event/marker timing must be reviewed")
    return {"manifest": entry, "original": original, "source": source,
            "original_semantics": old_data, "source_semantics": source_data}


def prepare(manifest):
    if manifest.get("schema_version") != 1 or not isinstance(manifest.get("mappings"), list) or not manifest["mappings"]:
        raise ValueError("Expected schema_version=1 and a nonempty explicit mappings array")
    if manifest.get("character") != "Siris-Freefin":
        raise ValueError("Manifest character must be Siris-Freefin")
    mesh = load("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny", unreal.SkeletalMesh)
    skeleton = mesh.get_editor_property("skeleton")
    clips = [validate_clip(x, skeleton) for x in manifest["mappings"]]
    for key in ["replace", "destination"]:
        values = [x["manifest"][key] for x in clips]
        if len(values) != len(set(values)):
            raise ValueError("Duplicate mapping " + key)
    layers, used = {}, set()
    for kind, source_path in LAYER_SOURCES.items():
        source = load(source_path, unreal.AnimBlueprint)
        if "BS_UP_TO_DATE" not in str(source.status):
            raise ValueError("Source layer must already compile cleanly: " + source_path)
        # Current concrete layers have inherited graphs and data-only defaults.
        # ParentAssetOverrides is not exposed to Python. Do not guess for changed layouts.
        if source.get_nodes_of_class(unreal.AnimGraphNode_Base):
            raise ValueError("Layer now contains local anim nodes; requires explicit graph/override adapter")
        defaults = cdo_reference_properties(source)
        occurrences = {name: [x for x in references(value) if any(x == y["original"].get_path_name() for y in clips)]
                       for name, value in defaults.items()}
        occurrences = {name: paths for name, paths in occurrences.items() if paths}
        if not occurrences:
            continue
        destination = LAYER_DESTINATIONS[kind]
        if unreal.EditorAssetLibrary.does_asset_exist(destination) or asset_file(destination).exists():
            raise ValueError("Layer destination already exists; refusing overwrite: " + destination)
        for paths in occurrences.values():
            used.update(paths)
        if kind == "rifle":
            for clip in clips:
                if clip["original"].get_path_name() in {x for paths in occurrences.values() for x in paths}:
                    review = clip["manifest"]["semantic_review"]
                    if review.get("source_weapon") != "rifle" and not review.get("rifle_pose_fit_evidence"):
                        raise ValueError("Freefin pistol/wingboard locomotion requires explicit rifle pose/hand-fit evidence")
        layers[kind] = {"source": source, "destination": destination, "occurrences": occurrences}
    unused = [x["manifest"]["replace"] for x in clips if x["original"].get_path_name() not in used]
    if unused:
        raise ValueError("Mappings do not address actual supported layer CDO references: " + ", ".join(unused))
    part = load(PART, unreal.Blueprint)
    part_cdo = unreal.get_default_object(part.generated_class())
    if not isinstance(part_cdo, unreal.LyraTaggedActor):
        raise ValueError("Siris part must implement LyraTaggedActor's GameplayTag interface")
    current_tags = part_cdo.get_editor_property("static_gameplay_tags")
    tag = unreal.GameplayTag()
    tag.import_text('(TagName="' + TAG + '")')
    registered = str(unreal.GameplayTagLibrary.get_tag_name(tag)) == TAG
    weapons = [load(x, unreal.Blueprint) for x in WEAPONS]
    weapon_state = {}
    for weapon in weapons:
        cdo = unreal.get_default_object(weapon.generated_class())
        weapon_state[package(weapon)] = {}
        for field in ["equipped_anim_set", "uneuipped_anim_set"]:
            value = cdo.get_editor_property(field)
            weapon_state[package(weapon)][field] = value.export_text()
            if TAG in value.export_text():
                raise ValueError("Siris layer rule already present; existing deployments require a reviewed update")
    modified = [PART] + WEAPONS
    preserved = list(LAYER_SOURCES.values()) + [
        BASE + "/Animations/ABP_Siris_Youyou", BASE + "/Animations/RTG_Siris_Youyou",
        "/Game/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase",
        "/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base"]
    existing = {str(asset_file(x).relative_to(PROJECT)): sha256(asset_file(x)) for x in modified + preserved}
    plan = {"mode": "plan", "engine": unreal.SystemLibrary.get_engine_version(), "character": "Siris-Freefin",
        "gameplay_tag": TAG, "tag_registered_in_current_process": registered,
        "required_config_line_if_missing": '+GameplayTagList=(Tag="' + TAG + '",DevComment="Siris Freefin animation layers")',
        "tag_config_file": str(PROJECT / "Config/DefaultGameplayTags.ini"),
        "tag_registration_note": "Add the config tag before a fresh UE commandlet. Importing an unknown tag produces an empty tag; apply refuses this case.",
        "part_static_gameplay_tags_before": current_tags.export_text(),
        "layers": {key: {"source": package(value["source"]), "destination": value["destination"],
                          "parent_class_preserved": unreal.BlueprintEditorLibrary.get_blueprint_parent_class(value["source"]).get_path_name(),
                          "actual_cdo_reference_occurrences": value["occurrences"]} for key, value in layers.items()},
        "clips": [{"mapping": x["manifest"], "original_semantics": x["original_semantics"],
                   "source_semantics": x["source_semantics"]} for x in clips],
        "weapon_animation_rules_before": weapon_state, "existing_files_sha256": existing,
        "modified_existing_assets": modified, "preserved_source_assets": preserved,
        "fallback": "All unmapped CDO references, weapon defaults and existing layer rules are retained.",
        "limits": ["Only non-additive AnimSequence data defaults in current concrete layers are supported.",
                   "Gameplay montages, weapon reload/fire/equip actions and AimOffsets require separate adapters.",
                   "Source provenance and pose-fit evidence remain review inputs, not machine-inferred game semantics."]}
    return plan, clips, layers, part, weapons, tag


def duplicate(source, destination):
    unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
    folder, name = destination.rsplit("/", 1)
    result = unreal.AssetToolsHelpers.get_asset_tools().duplicate_asset(name, folder, source)
    if not result or package(result) != destination:
        raise RuntimeError("Asset duplication failed: " + destination)
    unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
    return result


def compile_blueprint(asset):
    unreal.BlueprintEditorLibrary.compile_blueprint(asset)
    if "BS_UP_TO_DATE" not in str(asset.status):
        raise RuntimeError("Blueprint compile failed: " + asset.get_path_name())


def apply(prepared, command_line):
    plan, clips, layers, part, weapons, tag = prepared
    if not all(x in command_line.lower() for x in ["-run=pythonscript", "-unattended", "-nullrhi"]):
        raise ValueError("Apply is supported only in a fresh unattended Python commandlet with nullrhi")
    if not plan["tag_registered_in_current_process"]:
        raise ValueError("Siris GameplayTag is not registered. Add the planned config line and start a fresh commandlet before apply")
    dirty = {x.get_name() for x in unreal.EditorLoadingAndSavingUtils.get_dirty_content_packages()}
    if dirty & set(plan["modified_existing_assets"] + plan["preserved_source_assets"]):
        raise ValueError("Relevant assets have unsaved changes; refusing to overwrite them")
    for rel, expected in plan["existing_files_sha256"].items():
        if sha256(PROJECT / rel) != expected:
            raise RuntimeError("Asset changed after planning: " + rel)
    backup = PROJECT / "Saved" / ("SirisSnowbreakDeploy_" + datetime.now(timezone.utc).strftime("%Y%m%dT%H%M%SZ") + "_" + uuid.uuid4().hex[:8])
    backup.mkdir(parents=True, exist_ok=False)
    backups = {}
    for package_path in plan["modified_existing_assets"]:
        for extension in [".uasset", ".uexp", ".ubulk"]:
            original = asset_file(package_path).with_suffix(extension)
            if original.exists():
                rel = original.relative_to(PROJECT)
                dest = backup / rel
                dest.parent.mkdir(parents=True, exist_ok=True)
                shutil.copy2(original, dest)
                backups[rel.as_posix()] = sha256(dest)
    config = PROJECT / "Config/DefaultGameplayTags.ini"
    shutil.copy2(config, backup / "DefaultGameplayTags.ini")
    (backup / "manifest.json").write_text(json.dumps({"files": backups, "plan": plan}, ensure_ascii=False, indent=2), encoding="utf-8")
    result = {"mode": "apply", "backup": str(backup), "created_assets": [], "saved_shared_assets": [], "success": False}
    try:
        replacements = {}
        created = []
        for clip in clips:
            new = duplicate(clip["source"], clip["manifest"]["destination"])
            replacements[clip["original"].get_path_name()] = new
            created.append(new)
            result["created_assets"].append(package(new))
        layer_clones = {}
        for kind, layer in layers.items():
            cloned = duplicate(layer["source"], layer["destination"])
            result["created_assets"].append(package(cloned))
            compile_blueprint(cloned)
            cdo = unreal.get_default_object(cloned.generated_class())
            for name in layer["occurrences"]:
                cdo.set_editor_property(name, replace_value(cdo.get_editor_property(name), replacements))
            compile_blueprint(cloned)
            props = cdo_reference_properties(cloned)
            for name, original_value in cdo_reference_properties(layer["source"]).items():
                expected_paths = [replacements[x].get_path_name() if x in replacements else x for x in references(original_value)]
                if name not in props or references(props[name]) != expected_paths:
                    raise RuntimeError("Cloned layer changed an unexpected/fallback reference: " + name)
            for name, old_paths in layer["occurrences"].items():
                actual = references(props[name])
                for old in old_paths:
                    if old in actual or replacements[old].get_path_name() not in actual:
                        raise RuntimeError("Cloned layer lost replacement after compile: " + name)
            layer_clones[kind] = cloned
            created.append(cloned)
        # Persist all new assets before changing any shared selection references.
        for asset in created:
            unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
            if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
                raise RuntimeError("Could not save new asset " + asset.get_path_name())
        for weapon in weapons:
            cdo = unreal.get_default_object(weapon.generated_class())
            for kind, field in [("rifle", "equipped_anim_set"), ("unarmed", "uneuipped_anim_set")]:
                if kind not in layer_clones:
                    continue
                selection = cdo.get_editor_property(field).copy()
                default_before = selection.get_editor_property("default_layer")
                rules_before = [x.export_text() for x in selection.get_editor_property("layer_rules")]
                rule = unreal.LyraAnimLayerSelectionEntry()
                rule.set_editor_property("layer", layer_clones[kind].generated_class())
                rule.set_editor_property("required_tags", unreal.GameplayTagLibrary.make_gameplay_tag_container_from_tag(tag))
                selection.set_editor_property("layer_rules", [rule] + list(selection.get_editor_property("layer_rules")))
                cdo.set_editor_property(field, selection)
                actual = cdo.get_editor_property(field)
                if actual.get_editor_property("default_layer") != default_before or [x.export_text() for x in actual.get_editor_property("layer_rules")][1:] != rules_before:
                    raise RuntimeError("Weapon fallback/default rules changed unexpectedly")
            compile_blueprint(weapon)
        cdo = unreal.get_default_object(part.generated_class())
        existing_tags = list(unreal.GameplayTagLibrary.break_gameplay_tag_container(cdo.get_editor_property("static_gameplay_tags")))
        if all(str(unreal.GameplayTagLibrary.get_tag_name(x)) != TAG for x in existing_tags):
            existing_tags.append(tag)
        cdo.set_editor_property("static_gameplay_tags", unreal.GameplayTagLibrary.make_gameplay_tag_container_from_array(existing_tags))
        compile_blueprint(part)
        applied_tags = {str(unreal.GameplayTagLibrary.get_tag_name(x)) for x in unreal.GameplayTagLibrary.break_gameplay_tag_container(
            unreal.get_default_object(part.generated_class()).get_editor_property("static_gameplay_tags"))}
        if TAG not in applied_tags or not {str(unreal.GameplayTagLibrary.get_tag_name(x)) for x in existing_tags}.issubset(applied_tags):
            raise RuntimeError("Siris cosmetic tags did not survive blueprint compilation")
        for asset in weapons + [part]:
            if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
                raise RuntimeError("Could not save selection asset " + asset.get_path_name())
            result["saved_shared_assets"].append(package(asset))
        for package_path in plan["preserved_source_assets"]:
            rel = str(asset_file(package_path).relative_to(PROJECT))
            if sha256(PROJECT / rel) != plan["existing_files_sha256"][rel]:
                raise RuntimeError("Unexpected shared source modification: " + package_path)
        result["success"] = True
        unreal.LyraSirisAnimationEditorLibrary.finish_asset_compilation()
        result["requires_fresh_process_reload_and_runtime_numeric_validation"] = True
    except Exception as exc:
        # Commandlet owns this disposable process. Restore original files, never
        # delete user files. Any newly created assets remain listed and unreferenced.
        for rel in backups:
            shutil.copy2(backup / rel, PROJECT / rel)
        result["error"] = repr(exc)
        result["original_asset_files_restored_from_backup"] = True
        raise
    finally:
        (REPORT_DIR / "deployment-result.json").write_text(json.dumps(result, ensure_ascii=False, indent=2), encoding="utf-8")
    return result


def main():
    if not unreal.SystemLibrary.get_engine_version().startswith("5.9.0-60738873"):
        raise RuntimeError("Requires UE 5.9.0-60738873")
    command_line = unreal.SystemLibrary.get_command_line()
    _, _, arguments = unreal.SystemLibrary.parse_command_line(command_line)
    arguments = {str(k).lower(): str(v) for k, v in arguments.items()}
    mode = arguments.get("sirismode", "plan")
    if mode not in {"plan", "apply"}:
        raise ValueError("SirisMode must be plan or apply")
    REPORT_DIR.mkdir(parents=True, exist_ok=True)
    apply_called = False
    try:
        mapping_path = arguments.get("sirismapping")
        if not mapping_path:
            raise ValueError("Missing -SirisMapping=<explicit JSON>; no implicit or empty mapping deployment")
        manifest = json.loads(Path(mapping_path).resolve(strict=True).read_text(encoding="utf-8"))
        prepared = prepare(manifest)
        plan = prepared[0]
        (REPORT_DIR / "deployment-plan.json").write_text(json.dumps(plan, ensure_ascii=False, indent=2), encoding="utf-8")
        if mode == "apply":
            apply_called = True
            apply(prepared, command_line)
        print("SIRIS_SNOWBREAK_DEPLOY_" + mode.upper() + "_OK")
    except Exception as exc:
        (REPORT_DIR / "deployment-preflight-error.json").write_text(
            json.dumps({"mode": mode, "error": repr(exc), "apply_function_called": apply_called}, ensure_ascii=False, indent=2), encoding="utf-8")
        raise


if __name__ == "__main__":
    main()
