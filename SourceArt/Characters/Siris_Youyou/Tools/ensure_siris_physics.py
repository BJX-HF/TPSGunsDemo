import unreal

folder = '/Game/Characters/Siris_Youyou/Mesh'
name = 'SK_Siris_Youyou_PhysicsAsset'
path = folder + '/' + name
mesh = unreal.load_object(None, folder + '/SK_Siris_Youyou')
existing = unreal.load_object(None, path)
print('PHYS_EXISTING', existing)
if not existing:
    try:
        factory = unreal.PhysicsAssetFactory()
        for prop in ('preview_skeletal_mesh', 'skeletal_mesh'):
            try:
                factory.set_editor_property(prop, mesh)
                print('FACTORY_PROP', prop)
                break
            except Exception as e:
                print('FACTORY_PROP_ERR', prop, repr(e))
        existing = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.PhysicsAsset, factory)
        print('PHYS_FACTORY_CREATED', existing, existing.get_path_name() if existing else None)
    except Exception as e:
        print('PHYS_FACTORY_ERR', repr(e))
if not existing:
    try:
        sub = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
        existing = sub.create_physics_asset(mesh, True, 0)
        print('PHYS_SUB_CREATED', existing, existing.get_path_name() if existing else None)
    except Exception as e:
        print('PHYS_SUB_ERR', repr(e))
if existing:
    try:
        mesh.set_editor_property('physics_asset', existing)
    except Exception as e:
        print('SET_MESH_PHYS_ERR', repr(e))
    unreal.EditorAssetLibrary.save_asset(existing.get_path_name())
    unreal.EditorAssetLibrary.save_asset(mesh.get_path_name())
    print('PHYS_SAVED', existing.get_path_name())
print('MESH_ASSETS', unreal.EditorAssetLibrary.list_assets(folder, False, False))
