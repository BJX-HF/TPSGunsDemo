import unreal
from pathlib import Path

lines = []
subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
for p in ['/ShooterCore/Game/B_Hero_ShooterMannequin', '/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou', '/Game/Characters/Cosmetics/B_Manny']:
    bp = unreal.load_asset(p)
    lines.append('BP ' + p)
    handles = subsystem.k2_gather_subobject_data_for_blueprint(bp)
    for handle in handles:
        data = unreal.SubobjectDataBlueprintFunctionLibrary.get_data(handle)
        obj = unreal.SubobjectDataBlueprintFunctionLibrary.get_object(data)
        lines.append('SUB ' + str(obj))
        if isinstance(obj, unreal.SkeletalMeshComponent):
            for prop in ['skeletal_mesh', 'anim_class', 'visible', 'hidden_in_game', 'render_in_main_pass', 'owner_no_see', 'only_owner_see', 'override_materials', 'relative_scale3d', 'relative_location', 'relative_rotation', 'visibility_based_anim_tick_option']:
                try: lines.append(prop + '=' + str(obj.get_editor_property(prop)))
                except Exception as e: lines.append(str(e))
    actor = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).spawn_actor_from_class(bp.generated_class(), unreal.Vector(0,0,1000), transient=True)
    if actor:
        for comp in actor.get_components_by_class(unreal.SkeletalMeshComponent):
            lines.append('SPAWN ' + comp.get_name())
            for prop in ['skeletal_mesh', 'anim_class', 'visible', 'hidden_in_game', 'render_in_main_pass', 'owner_no_see', 'only_owner_see', 'override_materials', 'relative_scale3d']:
                lines.append(prop + '=' + str(comp.get_editor_property(prop)))
        unreal.get_editor_subsystem(unreal.EditorActorSubsystem).destroy_actor(actor)
Path(unreal.Paths.project_saved_dir(), 'SirisVisibilityDiagnostic.txt').write_text('\n'.join(lines), encoding='utf-8')
