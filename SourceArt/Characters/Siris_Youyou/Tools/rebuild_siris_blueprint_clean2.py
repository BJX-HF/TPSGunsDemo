import unreal

folder='/Game/Characters/Siris_Youyou/Blueprints'
path=folder+'/BP_Siris_Youyou'
legacy=folder+'/BP_Siris_Youyou_Legacy'
old=unreal.load_object(None,path)
parent_bp=unreal.load_object(None,'/ShooterCore/Game/B_Hero_ShooterMannequin')
parent=parent_bp.generated_class()
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
abp=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Animations/ABP_Siris_Youyou')
tools=unreal.AssetToolsHelpers.get_asset_tools()
print('OLD',old,'PARENT',parent)
if old:
    try:
        rd=unreal.AssetRenameData()
        rd.set_editor_property('asset',old)
        rd.set_editor_property('new_name','BP_Siris_Youyou_Legacy')
        rd.set_editor_property('new_package_path',folder)
        ok=tools.rename_assets([rd])
        print('RENAMED_LEGACY',ok)
    except Exception as e: print('RENAME_ERR',repr(e))

factory=unreal.BlueprintFactory(); factory.set_editor_property('parent_class',parent)
bp=tools.create_asset('BP_Siris_Youyou',folder,unreal.Blueprint,factory)
print('NEW',bp,'PARENT_NOW',unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp) if bp else None)
if bp:
    cdo=unreal.get_default_object(bp.generated_class())
    for comp in cdo.get_components_by_class(unreal.SkeletalMeshComponent):
        if comp.get_name()=='CharacterMesh0':
            comp.set_editor_property('skeletal_mesh',mesh)
            comp.set_editor_property('anim_class',abp.generated_class())
            print('MESH_BOUND')
    ok=unreal.BlueprintEditorLibrary.compile_blueprint(bp); print('COMPILE_RESULT',ok)
    unreal.EditorAssetLibrary.save_asset(path); print('SAVED',path)
    hero=unreal.load_object(None,'/ShooterCore/Game/HeroData_ShooterGame')
    hero.set_editor_property('pawn_class',bp.generated_class()); unreal.EditorAssetLibrary.save_asset(hero.get_path_name()); print('HERO_REBOUND')
