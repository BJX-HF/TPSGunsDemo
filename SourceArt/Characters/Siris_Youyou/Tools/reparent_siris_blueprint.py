import unreal

path='/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou'
bp=unreal.load_object(None,path)
parent_bp=unreal.load_object(None,'/ShooterCore/Game/B_Hero_ShooterMannequin')
parent=parent_bp.generated_class() if parent_bp else None
print('CURRENT_PARENT', unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp) if bp else None)
print('TARGET_PARENT', parent)
if bp and parent:
    unreal.BlueprintEditorLibrary.reparent_blueprint(bp,parent)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_asset(path)
    print('REPARENTED_SAVED', unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp))
    cdo=unreal.get_default_object(bp.generated_class())
    mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
    abp=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou')
    for comp in cdo.get_components_by_class(unreal.SkeletalMeshComponent):
        if comp.get_name()=='CharacterMesh0':
            comp.set_editor_property('skeletal_mesh',mesh)
            comp.set_editor_property('anim_class',abp.generated_class())
            print('COMP_REAPPLIED',comp.get_editor_property('skeletal_mesh'),comp.get_editor_property('anim_class'))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    unreal.EditorAssetLibrary.save_asset(path)
    print('FINAL_PARENT', unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp))
