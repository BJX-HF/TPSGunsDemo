import unreal
for c,n in [(unreal.SkeletalMeshEditorSubsystem,'create_physics_asset'),(unreal.PhysicsAssetFactory,'create_new')]: print(n,getattr(c,n).__doc__)
