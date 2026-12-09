"""Read-only reflection probe for the Siris animation layer deployment APIs."""
import json
import importlib.util
from pathlib import Path
import unreal

output = {"engine": unreal.SystemLibrary.get_engine_version(), "assets": {}}
for asset_path in [
    "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers",
    "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/ABP_UnarmedAnimLayers",
    "/Game/Characters/Siris_Youyou/Blueprints/B_Siris_CharacterPart",
]:
    asset = unreal.load_asset(asset_path)
    cdo = unreal.get_default_object(asset.generated_class())
    result = {"variables": {}}
    if isinstance(asset, unreal.AnimBlueprint):
        try:
            result["overrides"] = str(asset.get_editor_property("parent_asset_overrides"))
        except Exception as exc:
            result["overrides_api_unavailable"] = repr(exc)
    output["assets"][asset_path] = result
    for variable in unreal.BlueprintEditorLibrary.list_member_variable_names(asset, True):
        name = str(variable).rsplit(".", 1)[-1].rsplit(":", 1)[-1]
        try:
            value = cdo.get_editor_property(name)
            result["variables"][str(variable)] = {"type": type(value).__name__, "value": str(value),
                "public_names": [x for x in dir(value) if not x.startswith("_")] if isinstance(value, unreal.StructBase) else []}
            if isinstance(value, unreal.StructBase):
                result["variables"][str(variable)]["export_text"] = value.export_text()
        except Exception as exc:
            result["variables"][str(variable)] = {"error": repr(exc)}
    if isinstance(asset, unreal.AnimBlueprint):
        result["graphs"] = [x.get_name() for x in unreal.BlueprintEditorLibrary.list_graphs(asset)]
        result["all_anim_nodes"] = [x.get_class().get_name() for x in asset.get_nodes_of_class(unreal.AnimGraphNode_Base)]
    else:
        result["static_gameplay_tags"] = str(cdo.get_editor_property("static_gameplay_tags"))
output["tag_api"] = {"make_literal_gameplay_tag": str(getattr(unreal.GameplayTagLibrary, "make_literal_gameplay_tag", None)),
    "make_gameplay_tag_container_from_tag": str(getattr(unreal.GameplayTagLibrary, "make_gameplay_tag_container_from_tag", None)),
    "tag_struct_methods": [x for x in dir(unreal.GameplayTag) if not x.startswith("_")],
    "container_methods": [x for x in dir(unreal.GameplayTagContainer) if not x.startswith("_")]}
layer = unreal.load_asset("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers")
cardinals = unreal.get_default_object(layer.generated_class()).get_editor_property("Jog_Cardinals")
before = cardinals.export_text()
old_path = "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/MM_Rifle_Jog_Fwd.MM_Rifle_Jog_Fwd"
new_path = "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/MM_Unarmed_Jog_Fwd.MM_Unarmed_Jog_Fwd"
assert old_path in before
detached = cardinals.copy()
detached.import_text(before.replace(old_path, new_path))
output["detached_struct_reference_replacement"] = {"before": before, "after": detached.export_text(),
    "original_unchanged": cardinals.export_text() == before,
    "copied_struct_reference_changed": new_path in detached.export_text() and old_path not in detached.export_text()}
assert output["detached_struct_reference_replacement"]["original_unchanged"]
assert output["detached_struct_reference_replacement"]["copied_struct_reference_changed"]
tag = unreal.GameplayTag()
tag.import_text('(TagName="Cosmetic.AnimationStyle.Feminine")')
output["tag_api"]["existing_tag_roundtrip"] = tag.export_text()
tag_unknown = unreal.GameplayTag()
tag_unknown.import_text('(TagName="Cosmetic.AnimationStyle.SirisYouyou")')
output["tag_api"]["proposed_tag_roundtrip"] = tag_unknown.export_text()
sequence = unreal.load_asset("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/MM_Rifle_Jog_Fwd")
output["sequence_semantics_read_api"] = {
    "additive": str(unreal.AnimationLibrary.get_additive_animation_type(sequence)),
    "root_motion": unreal.AnimationLibrary.is_root_motion_enabled(sequence),
    "curves": [str(x) for x in unreal.AnimationLibrary.get_animation_curve_names(sequence, unreal.RawCurveTrackTypes.RCT_FLOAT)],
    "sync_markers": [str(x) for x in unreal.AnimationLibrary.get_animation_sync_markers(sequence)],
    "notify_names": [str(x) for x in unreal.AnimationLibrary.get_animation_notify_event_names(sequence)]}
module_path = Path(__file__).with_name("deploy_snowbreak_animation_layers.py")
spec = importlib.util.spec_from_file_location("siris_deployment_probe", module_path)
deploy = importlib.util.module_from_spec(spec)
spec.loader.exec_module(deploy)
replacement = unreal.load_asset(new_path.split(".")[0])
roundtrip = deploy.replace_value(cardinals, {old_path: replacement})
assert deploy.references(roundtrip).count(new_path) == 1
assert cardinals.export_text() == before
output["deployment_module_detached_tests"] = {
    "struct_replacement": new_path in deploy.references(roundtrip),
    "array_replacement": deploy.references(deploy.replace_value([sequence], {old_path: replacement})) == [new_path],
    "idle_role": deploy.infer_role("/Game/Test/MM_Rifle_Idle_Hipfire") == "idle",
    "real_cdo_reference_property_count": len(deploy.cdo_reference_properties(layer)),
    "parse_command_line": str(unreal.SystemLibrary.parse_command_line(unreal.SystemLibrary.get_command_line())),
    "dirty_packages_read_api": hasattr(unreal.EditorLoadingAndSavingUtils, "get_dirty_content_packages")}
try:
    deploy.prepare({"schema_version": 1, "character": "Siris-Freefin", "mappings": []})
except ValueError:
    output["deployment_module_detached_tests"]["empty_mapping_rejected"] = True
else:
    raise AssertionError("Empty mappings were accepted")
weapon = unreal.load_asset("/ShooterCore/Weapons/Rifle/B_WeaponInstance_ak47")
selection = unreal.get_default_object(weapon.generated_class()).get_editor_property("equipped_anim_set")
selection_before = selection.export_text()
copied_selection = selection.copy()
rule = unreal.LyraAnimLayerSelectionEntry()
rule.set_editor_property("layer", layer.generated_class())
rule.set_editor_property("required_tags", unreal.GameplayTagLibrary.make_gameplay_tag_container_from_tag(tag))
copied_selection.set_editor_property("layer_rules", [rule] + list(copied_selection.get_editor_property("layer_rules")))
assert selection.export_text() == selection_before
assert len(copied_selection.get_editor_property("layer_rules")) == len(selection.get_editor_property("layer_rules")) + 1
part_cdo = unreal.get_default_object(unreal.load_asset("/Game/Characters/Siris_Youyou/Blueprints/B_Siris_CharacterPart").generated_class())
tags_before = part_cdo.get_editor_property("static_gameplay_tags").export_text()
copied_tags = unreal.GameplayTagLibrary.make_gameplay_tag_container_from_array(
    list(unreal.GameplayTagLibrary.break_gameplay_tag_container(part_cdo.get_editor_property("static_gameplay_tags"))) + [tag])
assert part_cdo.get_editor_property("static_gameplay_tags").export_text() == tags_before
output["deployment_module_detached_tests"].update({"weapon_rule_prepend_without_original_mutation": True,
    "tag_append_without_original_mutation": True, "copied_tags": copied_tags.export_text()})
Path(unreal.Paths.project_saved_dir(), "SirisYouyouAnimation/deployment-api-probe.json").write_text(
    json.dumps(output, ensure_ascii=False, indent=2), encoding="utf-8")
