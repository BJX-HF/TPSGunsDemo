"""Keep Lyra's animation driver; retarget its final pose onto a player cosmetic."""
import shutil
from datetime import datetime
from pathlib import Path
import unreal

BASE = '/Game/Characters/Siris_Youyou'
lib = unreal.EditorAssetLibrary
project = Path(unreal.Paths.project_dir())
backup = project / 'Saved' / ('SirisRuntimeBackup_' + datetime.now().strftime('%Y%m%d_%H%M%S'))
for folder in ['Content/Characters/Siris_Youyou', 'Plugins/GameFeatures/ShooterCore/Content/Game', 'Plugins/GameFeatures/ShooterCore/Content/Experiences']:
    src = project / folder
    if src.exists():
        shutil.copytree(src, backup / folder)
print('BACKUP', backup)

def save(asset):
    if isinstance(asset, unreal.Blueprint):
        unreal.BlueprintEditorLibrary.compile_blueprint(asset)
        assert 'BS_UP_TO_DATE' in str(asset.status), (asset, asset.status)
    assert lib.save_loaded_asset(asset, False), asset

abp = unreal.load_asset(BASE + '/Animations/ABP_Siris_Youyou')
graph = next(g for g in unreal.BlueprintEditorLibrary.list_graphs(abp) if g.get_name() == 'AnimGraph')
editor = unreal.BlueprintGraphEditor.get_graph_editor(graph)
old = [n for n in editor.list_all_nodes() if isinstance(n, unreal.AnimGraphNode_SequencePlayer)]
retargets = [n for n in editor.list_all_nodes() if isinstance(n, unreal.AnimGraphNode_RetargetPoseFromMesh)]
node = retargets[0] if retargets else editor.create_node_from_name('Misc.|RetargetPoseFromMesh', unreal.Vector2D(-1200, 0), [])
settings = node.get_editor_property('node')
settings.set_editor_property('ik_retargeter_asset', unreal.load_asset(BASE + '/Animations/RTG_Siris_Youyou'))
node.set_editor_property('node', settings)
for previous in old:
    targets = list(previous.find_output_pin('Pose').list_connected_pins())
    editor.remove_nodes([previous])
    for target in targets:
        assert node.find_output_pin('Pose').try_create_connection(target)
save(abp)
print('RETARGET_GRAPH_SAVED')

part_path = BASE + '/Blueprints/B_Siris_CharacterPart'
part = unreal.load_asset(part_path) if lib.does_asset_exist(part_path) else lib.duplicate_asset('/Game/Characters/Cosmetics/B_Manny', part_path)
subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
for handle in subsystem.k2_gather_subobject_data_for_blueprint(part):
    data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
    component = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
    if isinstance(component, unreal.SkeletalMeshComponent):
        component.set_editor_property('skeletal_mesh', unreal.load_asset(BASE + '/Mesh/SK_Siris_Youyou'))
        component.set_editor_property('anim_class', abp.generated_class())
        component.set_editor_property('override_materials', [])
        component.set_editor_property('visibility_based_anim_tick_option', unreal.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)
save(part)
print('CHARACTER_PART_SAVED')
exec((project / 'SourceArt/Characters/Siris_Youyou/Tools/configure_siris_weapon_fit.py').read_text(encoding='utf-8'), {'__name__':'__main__'})

selector_path = BASE + '/Blueprints/B_Siris_PlayerAppearance'
if lib.does_asset_exist(selector_path):
    selector = unreal.load_asset(selector_path)
else:
    factory = unreal.BlueprintFactory()
    factory.set_editor_property('parent_class', unreal.LyraControllerComponent_CharacterParts)
    selector = unreal.AssetToolsHelpers.get_asset_tools().create_asset('B_Siris_PlayerAppearance', BASE + '/Blueprints', unreal.Blueprint, factory)
entry = unreal.LyraControllerCharacterPartEntry()
part_def = unreal.LyraCharacterPart()
part_def.set_editor_property('part_class', part.generated_class())
entry.set_editor_property('part', part_def)
unreal.get_default_object(selector.generated_class()).set_editor_property('character_parts', [entry])
save(selector)
print('PLAYER_SELECTOR_SAVED')

original = unreal.load_asset('/ShooterCore/Game/B_Hero_ShooterMannequin')
for pawn in [original, unreal.load_asset(BASE + '/Blueprints/BP_Siris_Youyou')]:
    cdo = unreal.get_default_object(pawn.generated_class())
    component = cdo.get_component_by_class(unreal.SkeletalMeshComponent)
    component.set_editor_property('skeletal_mesh', unreal.load_asset('/Game/Characters/Heroes/Mannequin/Meshes/SKM_Manny_Invis'))
    component.set_editor_property('anim_class', unreal.load_asset('/Game/Characters/Heroes/Mannequin/Animations/ABP_Mannequin_Base').generated_class())
    component.set_editor_property('visibility_based_anim_tick_option', unreal.VisibilityBasedAnimTickOption.ALWAYS_TICK_POSE_AND_REFRESH_BONES)
    save(pawn)
hero = unreal.load_asset('/ShooterCore/Game/HeroData_ShooterGame')
hero.set_editor_property('pawn_class', original.generated_class())
save(hero)

experience = unreal.load_asset('/ShooterCore/Experiences/B_ShooterGame_Perf')
action = unreal.load_object(None, '/ShooterCore/Experiences/B_ShooterGame_Perf.Default__B_ShooterGame_Perf_C:GameFeatureAction_AddComponents_0')
entries = [e for e in action.get_editor_property('ComponentList') if not any(s in str(e.get_editor_property('ComponentClass')) for s in ['B_PickRandomCharacter', 'B_Siris_PlayerAppearance'])]
for actor, component in [('/Script/LyraGame.LyraPlayerBotController', '/Game/Characters/Cosmetics/B_PickRandomCharacter.B_PickRandomCharacter_C'), ('/Script/LyraGame.LyraPlayerController', selector_path + '.B_Siris_PlayerAppearance_C')]:
    e = entries[0].copy()
    e.set_editor_property('ActorClass', unreal.load_class(None, actor))
    e.set_editor_property('ComponentClass', unreal.load_class(None, component))
    e.set_editor_property('bClientComponent', False)
    e.set_editor_property('bServerComponent', True)
    e.set_editor_property('AdditionFlags', 0)
    entries.append(e)
action.set_editor_property('ComponentList', entries)
save(experience)
print('CONTROLLER_ROUTING_SAVED')

master = unreal.load_asset(BASE + '/Materials/M_Siris_Youyou_Master')
master.set_editor_property('used_with_skeletal_mesh', True)
unreal.MaterialEditingLibrary.recompile_material(master)
save(master)
print('SIRIS_RUNTIME_REPAIR_COMPLETE')
