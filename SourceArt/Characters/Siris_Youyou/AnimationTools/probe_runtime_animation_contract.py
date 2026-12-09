"""Read-only root-motion modes and original weapon IK coordinate offsets."""
import importlib.util
import json
from pathlib import Path
import unreal

spec = importlib.util.spec_from_file_location("siris_math",Path(__file__).with_name("prepare_lyra_source_clips.py"))
m = importlib.util.module_from_spec(spec)
spec.loader.exec_module(m)
mesh = unreal.load_asset("/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny")
mod = unreal.SkeletonModifier()
assert mod.set_skeletal_mesh(mesh)
names = [str(x) for x in mod.get_all_bone_names()]
parents = {n:str(mod.get_parent_name(n)) for n in names}
report = {"root_motion_modes":{},"template_helper_offsets":{}}
paths = ["/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base",
    "/Game/Characters/Heroes/Mannequin/Animations/LinkedLayers/ABP_ItemAnimLayersBase",
    "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/ABP_RifleAnimLayers",
    "/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Unarmed/ABP_UnarmedAnimLayers"]
for path in paths:
    asset = unreal.load_asset(path)
    report["root_motion_modes"][path] = str(unreal.get_default_object(asset.generated_class()).get_editor_property("root_motion_mode"))
for style in ["Hipfire","ADS"]:
    seq = unreal.load_asset("/Game/Characters/Heroes/Mannequin/Animations/Locomotion/Rifle/MM_Rifle_Idle_"+style)
    samples = []
    for t in [0,float(seq.sequence_length)/2,float(seq.sequence_length)]:
        local = dict(zip(names,[m.numeric(x) for x in unreal.AnimationLibrary.get_bone_poses_for_time(seq,names,t,False,mesh)]))
        world = m.worlds(local,names,parents)
        samples.append({"time":t, "offsets":{helper:m.relative(world[helper],world[bone]) for helper,bone in
            [("ik_hand_gun","hand_r"),("ik_hand_r","hand_r"),("ik_hand_l","hand_l"),("ik_foot_l","foot_l"),("ik_foot_r","foot_r")]}})
    report["template_helper_offsets"][style] = samples
Path(unreal.Paths.project_saved_dir(),"SirisYouyouAnimation/runtime-contract-probe.json").write_text(json.dumps(report,indent=2),encoding="utf-8")
print("RUNTIME_ANIMATION_CONTRACT_PROBE_OK")
