import unreal

folder='/Game/Characters/Siris_Youyou/Blueprints'
name='BP_Siris_Youyou'
path=folder+'/'+name
old=unreal.load_object(None,path)
parent_bp=unreal.load_object(None,'/ShooterCore/Game/B_Hero_ShooterMannequin')
parent=parent_bp.generated_class() if parent_bp else None
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
abp=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou')
print('OLD',old,'PARENT',parent)
if old:
    try:
        unreal.EditorAssetLibrary.delete_asset(path)
        print('OLD_DELETED')
    except Exception as e:
        print('OLD_DELETE_ERR',repr(e))

factory=unreal.BlueprintFactory()
factory.set_editor_property('parent_class',parent)
bp=unreal.AssetToolsHelpers.get_asset_tools().create_asset(name,folder,unreal.Blueprint,factory)
print('NEW',bp,'PARENT_NOW',unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp) if bp else None)
if bp:
    cdo=unreal.get_default_object(bp.generated_class())
    for comp in cdo.get_components_by_class(unreal.SkeletalMeshComponent):
        if comp.get_name()=='CharacterMesh0':
            comp.set_editor_property('skeletal_mesh',mesh)
            comp.set_editor_property('anim_class',abp.generated_class())
            print('MESH_BOUND',comp.get_editor_property('skeletal_mesh'),comp.get_editor_property('anim_class'))
    ok=unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    print('COMPILE_RESULT',ok)
    unreal.EditorAssetLibrary.save_asset(path)
    print('SAVED',path)

hero=unreal.load_object(None,'/ShooterCore/Game/HeroData_ShooterGame')
if hero and bp:
    hero.set_editor_property('pawn_class',bp.generated_class())
    unreal.EditorAssetLibrary.save_asset(hero.get_path_name())
    print('HERO_REBOUND',hero.get_editor_property('pawn_class'))
