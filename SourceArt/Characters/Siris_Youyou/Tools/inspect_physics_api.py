import unreal
pa=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_PhysicsAsset')
print('PA_DIR',[x for x in dir(pa) if not x.startswith('_')])
print('SUB_DIR',[x for x in dir(unreal.SkeletalMeshEditorSubsystem) if 'phys' in x.lower() or 'body' in x.lower() or 'asset' in x.lower()])
print('PA_PROPS',[x for x in dir(pa) if 'body' in x.lower() or 'constraint' in x.lower() or 'bone' in x.lower()])
