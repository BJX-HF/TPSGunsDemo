"""Read-only assertions in PIE after the normal Lyra experience has loaded."""
import unreal,json
from pathlib import Path
world=unreal.EditorLevelLibrary.get_game_world()
assert world,'Start L_ShooterPerf in PIE first'
pawn=unreal.GameplayStatics.get_player_pawn(world,0)
assert pawn,'Wait for the player to spawn'
meshes=pawn.get_components_by_class(unreal.SkeletalMeshComponent)
source=next(m for m in meshes if m.get_name()=='CharacterMesh0')
driver=next(m for m in meshes if m.get_name()=='CosmeticWeaponDriver')
assert 'ABP_Mannequin_Base' in source.get_anim_instance().get_class().get_name()
assert driver.get_editor_property('leader_pose_component')==source
assert (driver.get_editor_property('relative_location')-unreal.Vector(0,0,12)).length()<0.001
assert (driver.get_editor_property('relative_scale3d')-unreal.Vector(0.82,0.82,0.82)).length()<0.001
actors=unreal.GameplayStatics.get_all_actors_of_class(world,unreal.Actor)
weapons=[]
bot_count=0
for actor in actors:
    root=actor.get_editor_property('root_component')
    if root and root.get_attach_parent()==driver:
        weapons.append({'actor':actor.get_name(),'socket':str(root.get_attach_socket_name()),'scale':str(actor.get_actor_scale3d())})
    if isinstance(actor,unreal.Character) and actor!=pawn:
        assert not any(m.get_name()=='CosmeticWeaponDriver' for m in actor.get_components_by_class(unreal.SkeletalMeshComponent)),actor
        bot_count+=1
assert weapons,'Player weapon must attach to the cosmetic socket driver'
assert bot_count>0,'This verification expects the performance map bots'
report={'original_state_machine':True,'weapon_scale':0.82,'weapon_offset_z_cm':12,'weapons':weapons,'unmodified_bot_pawns':bot_count,'failures':0}
Path(unreal.Paths.project_saved_dir(),'SirisWeaponRuntimeValidation.json').write_text(json.dumps(report,ensure_ascii=False,indent=2),encoding='utf-8')
print('SIRIS_WEAPON_RUNTIME_PASS',report)
