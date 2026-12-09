"""Generate an offline integration plan from the read-only UE audit.

This command only writes JSON and never imports assets or modifies Content.
Optional mapping JSON: {"/Game/.../MM_Rifle_Idle_Hipfire":
"/Game/Characters/Siris_Youyou/Animations/SnowbreakManny/NativeIdle"}.
"""
import argparse
import json
from pathlib import Path


BASE = "/Game/Characters/Siris_Youyou/Animations"
LAYERS = {
    "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers": BASE + "/SnowbreakLayers/ABP_Siris_Rifle",
    "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/ABP_UnarmedAnimLayers": BASE + "/SnowbreakLayers/ABP_Siris_Unarmed",
}


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--audit", type=Path, required=True)
    parser.add_argument("--mapping", type=Path)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    audit = json.loads(args.audit.read_text(encoding="utf-8"))
    if audit.get("errors") or audit.get("changed_asset_files"):
        raise ValueError("A clean completed project audit is required")
    mapping = json.loads(args.mapping.read_text(encoding="utf-8")) if args.mapping else {}
    if not isinstance(mapping, dict):
        raise ValueError("Mapping must be an object from Lyra asset path to imported Manny asset path")
    blueprints = audit["blueprints"]
    candidates = {}
    for original in LAYERS:
        if original not in blueprints:
            raise ValueError("Missing audited layer: " + original)
        for dependency in blueprints[original]["dependencies"]:
            if "/Animations/" not in dependency or dependency.rsplit("/", 1)[-1].startswith("ABP_"):
                continue
            entry = candidates.setdefault(dependency, {"lyra_asset": dependency, "used_by_layers": [],
                "source_manny_asset": None, "status": "source_clip_needed", "preserve_original_if_unmapped": True})
            entry["used_by_layers"].append(original)
    unknown = set(mapping) - set(candidates)
    if unknown:
        raise ValueError("Mapping references unaudited Lyra assets: " + ", ".join(sorted(unknown)))
    for original, source in mapping.items():
        if not isinstance(source, str) or not source.startswith(BASE + "/SnowbreakManny/") or "." in source:
            raise ValueError("Mapped source must be a package path inside SnowbreakManny: " + repr(source))
        if any(segment in {"", ".", ".."} for segment in source.split("/")[1:]):
            raise ValueError("Invalid source asset path: " + source)
        candidates[original].update(source_manny_asset=source, status="requires_ue_asset_and_semantics_validation")
    weapon_rules = []
    for original in blueprints:
        if "/B_WeaponInstance_" not in original:
            continue
        entry = blueprints[original]
        weapon_rules.append({"weapon_instance": original,
            "existing_equipped": entry.get("equipped_anim_set"),
            "existing_unequipped": entry.get("uneuipped_anim_set"),
            "proposed_first_rule_required_tag": "Cosmetic.AnimationStyle.SirisYouyou",
            "proposed_equipped_layer": LAYERS[next(x for x in LAYERS if "/Rifle/" in x)],
            "proposed_unequipped_layer": LAYERS[next(x for x in LAYERS if "/Unarmed/" in x)],
            "preserve_existing_defaults_and_rules": True})
    plan = {"plan_only": True, "audit_engine": audit["engine"], "audit_timestamp_utc": audit["timestamp_utc"],
        "copies": [{"source": src, "destination": dst, "keep_current_parent_class": blueprints[src]["parent_class"]}
                   for src, dst in LAYERS.items()],
        "weapon_selection_rules": weapon_rules,
        "mapping": [candidates[x] for x in sorted(candidates)],
        "mapped_count": len(mapping), "unmapped_count": len(candidates) - len(mapping),
        "required_before_apply": [
            "Import matching native source skeleton and clips into isolated SnowbreakSource assets.",
            "Retarget and validate clips on Manny skeleton before recording SnowbreakManny paths.",
            "Back up any shared WeaponInstance before inserting a Siris-only first rule.",
            "Expose Cosmetic.AnimationStyle.SirisYouyou through the cosmetic GameplayTag system; Actor tags do not select animation layers.",
            "Validate per-asset type: AimOffset, additive and sequence slots are not interchangeable.",
            "Preserve Lyra curves, state-machine timing, slots, gameplay notifies, recoil and two-hand IK.",
            "Inspect Blueprint inherited asset overrides and graphs when applying; this plan does not edit or resolve them.",
            "Extend runtime numerical validation to the actual new imported clips; old baseline tests alone are insufficient."]}
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(plan, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"ANIMATION_MAPPING_PLAN_OK candidates={len(candidates)} mapped={len(mapping)} output={args.output}")


if __name__ == "__main__":
    main()
