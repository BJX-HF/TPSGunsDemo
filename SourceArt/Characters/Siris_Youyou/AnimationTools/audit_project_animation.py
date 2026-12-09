"""Read-only UE 5.8.2 audit. Writes reports under Saved; never saves assets.

Run with UnrealEditor-Cmd -run=pythonscript -script=<this file> -unattended
-nullrhi -NoSound. No map, PIE session or editor UI is opened.
"""
import hashlib
import json
from datetime import datetime, timezone
from pathlib import Path

import unreal


BASE = "/Game/Characters/Siris_Youyou"
PROJECT = Path(unreal.Paths.project_dir()).resolve()
OUT = PROJECT / "Saved" / "SirisYouyouAnimation"
OUT.mkdir(parents=True, exist_ok=True)
VERSION = unreal.SystemLibrary.get_engine_version()
if not VERSION.startswith("5.8.2-56702186"):
    raise RuntimeError("Expected UE 5.8.2-56702186; got " + VERSION)

report = {"timestamp_utc": datetime.now(timezone.utc).isoformat(),
          "engine": VERSION, "read_only": True, "errors": [], "assets": {},
          "blueprints": {}, "meshes": {}, "rigs": {}, "retargeter": {},
          "file_hashes_before": {}}


def path(obj):
    return obj.get_path_name() if obj else None


def attempt(label, fn):
    try:
        return fn()
    except Exception as exc:
        report["errors"].append({"context": label, "error": repr(exc)})
        return None


def transform(value):
    return {"translation": [value.translation.x, value.translation.y, value.translation.z],
            "rotation_xyzw": [value.rotation.x, value.rotation.y, value.rotation.z, value.rotation.w],
            "scale": [value.scale3d.x, value.scale3d.y, value.scale3d.z]}


def sha256(filename):
    with filename.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


# Preserve evidence that this audit never changed existing project assets.
files = list((PROJECT / "Content/Characters/Siris_Youyou").rglob("*.uasset"))
files += list((PROJECT / "Content/Characters/Heroes/Mannequin/Animations").rglob("*.uasset"))
for rel in ["Plugins/GameFeatures/ShooterCore/Content/Game/B_Hero_ShooterMannequin.uasset",
            "Plugins/GameFeatures/ShooterCore/Content/Game/HeroData_ShooterGame.uasset",
            "Plugins/GameFeatures/ShooterCore/Content/Experiences/B_ShooterGame_Perf.uasset"]:
    files.append(PROJECT / rel)
for filename in files:
    report["file_hashes_before"][filename.relative_to(PROJECT).as_posix()] = sha256(filename)

registry = unreal.AssetRegistryHelpers.get_asset_registry()
registry.wait_for_completion()
deps = unreal.AssetRegistryDependencyOptions()
subobjects = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)

bp_paths = [BASE + "/Animations/ABP_Siris_Youyou", BASE + "/Blueprints/B_Siris_CharacterPart",
            BASE + "/Blueprints/B_Siris_PlayerAppearance", "/ShooterCore/Game/B_Hero_ShooterMannequin",
            "/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base",
            "/Game/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase",
            "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/ABP_UnarmedAnimLayers",
            "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers",
            "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers_Feminine",
            "/ShooterCore/Weapons/Rifle/B_ak47", "/ShooterCore/Weapons/Rifle/B_WeaponInstance_ak47",
            "/ShooterCore/Weapons/Rifle/B_WeaponInstance_Rifle"]
node_classes = ["AnimGraphNode_RetargetPoseFromMesh", "AnimGraphNode_AnimDynamics",
                "AnimGraphNode_SequencePlayer", "AnimGraphNode_SequenceEvaluator",
                "AnimGraphNode_BlendSpacePlayer", "AnimGraphNode_StateMachine",
                "AnimGraphNode_LinkedAnimLayer", "AnimGraphNode_LinkedAnimGraph",
                "AnimGraphNode_Slot", "AnimGraphNode_ControlRig"]
for asset_path in bp_paths:
    asset = unreal.load_asset(asset_path)
    if not asset:
        report["errors"].append({"context": asset_path, "error": "Missing asset"})
        continue
    entry = {"path": path(asset), "status": str(asset.status),
             "parent_class": path(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(asset)),
             "dependencies": sorted(str(x) for x in registry.get_dependencies(asset_path, deps)),
             "components": [], "nodes": {}}
    report["blueprints"][asset_path] = entry
    if isinstance(asset, unreal.AnimBlueprint):
        entry["target_skeleton"] = path(asset.get_editor_property("target_skeleton"))
        entry["graphs"] = [x.get_name() for x in unreal.BlueprintEditorLibrary.list_graphs(asset)]
        for name in node_classes:
            cls = getattr(unreal, name, None)
            if not cls:
                continue
            nodes = asset.get_nodes_of_class(cls)
            entry["nodes"][name] = []
            for node in nodes:
                item = {"name": node.get_name()}
                settings = attempt(asset_path + ":" + name, lambda: node.get_editor_property("node"))
                if settings is not None:
                    # Only query known data properties; never write graph or asset data.
                    properties = {
                        "AnimGraphNode_RetargetPoseFromMesh": ["ik_retargeter_asset", "retarget_from"],
                        "AnimGraphNode_SequencePlayer": ["sequence"],
                        "AnimGraphNode_SequenceEvaluator": ["sequence"],
                        "AnimGraphNode_BlendSpacePlayer": ["blend_space"],
                        "AnimGraphNode_Slot": ["slot_name"],
                    }.get(name, [])
                    for prop in properties:
                        value = attempt(asset_path + ":" + name + "." + prop,
                                        lambda prop=prop: settings.get_editor_property(prop))
                        item[prop] = path(value) if isinstance(value, unreal.Object) else str(value)
                entry["nodes"][name].append(item)
    cdo = unreal.get_default_object(asset.generated_class())
    entry["cdo_animation_assets"] = {}
    for name in dir(cdo):
        if name.startswith("_"):
            continue
        try:
            value = cdo.get_editor_property(name)
        except Exception:
            continue
        if isinstance(value, unreal.AnimationAsset):
            entry["cdo_animation_assets"][name] = path(value)
    entry["tags"] = [str(x) for x in cdo.get_editor_property("tags")] if isinstance(cdo, unreal.Actor) else []
    if "PlayerAppearance" in asset_path:
        entry["character_parts"] = [path(x.get_editor_property("part").get_editor_property("part_class"))
                                    for x in cdo.get_editor_property("character_parts")]
    if "B_WeaponInstance_" in asset_path:
        for prop in ["equipped_anim_set", "uneuipped_anim_set"]:
            value = attempt(asset_path + "." + prop, lambda prop=prop: cdo.get_editor_property(prop))
            if value:
                entry[prop] = {"default_layer": path(value.get_editor_property("default_layer")),
                               "layer_rules": [{"layer": path(x.get_editor_property("layer")),
                                                "required_tags": str(x.get_editor_property("required_tags"))}
                                               for x in value.get_editor_property("layer_rules")]}
    for handle in subobjects.k2_gather_subobject_data_for_blueprint(asset):
        component = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(
            unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle))
        if isinstance(component, unreal.SkeletalMeshComponent):
            entry["components"].append({"name": component.get_name(),
                "mesh": path(component.get_editor_property("skeletal_mesh")),
                "anim_class": path(component.get_editor_property("anim_class")),
                "tick_option": str(component.get_editor_property("visibility_based_anim_tick_option"))})

for mesh_path in [BASE + "/Mesh/SK_Siris_Youyou", "/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny"]:
    mesh = unreal.load_asset(mesh_path)
    modifier = unreal.SkeletonModifier()
    if not mesh or not modifier.set_skeletal_mesh(mesh):
        raise RuntimeError("Unable to read mesh " + mesh_path)
    bones = [{"name": str(name), "parent": str(modifier.get_parent_name(name)),
              "local_reference": transform(modifier.get_bone_transform(name, False)),
              "global_reference": transform(modifier.get_bone_transform(name, True))}
             for name in modifier.get_all_bone_names()]
    report["meshes"][mesh_path] = {"skeleton": path(mesh.get_editor_property("skeleton")),
                                   "bone_count": len(bones), "bones": bones}

retarget = unreal.load_asset(BASE + "/Animations/RTG_Siris_Youyou")
controller = unreal.IKRetargeterController.get_controller(retarget)
for side in [unreal.RetargetSourceOrTarget.SOURCE, unreal.RetargetSourceOrTarget.TARGET]:
    rig = controller.get_ik_rig(side)
    rig_controller = unreal.IKRigController.get_controller(rig)
    chains = [{"name": str(c.chain_name),
               "start": str(rig_controller.get_retarget_chain_start_bone(c.chain_name)),
               "end": str(rig_controller.get_retarget_chain_end_bone(c.chain_name)),
               "goal": str(rig_controller.get_retarget_chain_goal(c.chain_name))}
              for c in rig_controller.get_retarget_chains()]
    report["rigs"][str(side)] = {"path": path(rig), "retarget_root": str(rig_controller.get_retarget_root()),
                                "solver_count": rig_controller.get_num_solvers(), "chains": chains}
report["retargeter"] = {"path": path(retarget), "operations": [
    {"name": str(controller.get_op_name(i)), "class": controller.get_op_controller(i).get_class().get_name(),
     "settings": str(controller.get_op_controller(i).get_settings())}
    for i in range(controller.get_num_retarget_ops())]}

action = unreal.load_object(None, "/ShooterCore/Experiences/B_ShooterGame_Perf.Default__B_ShooterGame_Perf_C:GameFeatureAction_AddComponents_0")
report["controller_routes"] = [{"actor_class": path(x.get_editor_property("ActorClass")),
                                "component_class": path(x.get_editor_property("ComponentClass")),
                                "server": x.get_editor_property("bServerComponent")}
                               for x in action.get_editor_property("ComponentList")]
hero = unreal.load_asset("/ShooterCore/Game/HeroData_ShooterGame")
report["hero_pawn_class"] = path(hero.get_editor_property("pawn_class"))
for asset_path in unreal.EditorAssetLibrary.list_assets(BASE + "/Animations", True, False):
    obj = unreal.load_asset(asset_path)
    if isinstance(obj, unreal.AnimSequence):
        package_name = obj.get_outermost().get_name() if hasattr(obj, "get_outermost") else obj.get_path_name().split(".")[0]
        report["assets"][path(obj)] = {"skeleton": path(obj.get_editor_property("skeleton")),
            "length_seconds": obj.get_editor_property("sequence_length"),
            "referencers": sorted(str(x) for x in registry.get_referencers(package_name, deps))}

report["changed_asset_files"] = [rel for rel, digest in report["file_hashes_before"].items()
                                  if sha256(PROJECT / rel) != digest]
output = OUT / "project-animation-audit.json"
output.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
if report["changed_asset_files"]:
    raise RuntimeError("Read-only audit found changed asset files")
if report["errors"]:
    raise RuntimeError("Audit recorded errors; see " + str(output))
print("SIRIS_ANIMATION_AUDIT_OK " + str(output))
