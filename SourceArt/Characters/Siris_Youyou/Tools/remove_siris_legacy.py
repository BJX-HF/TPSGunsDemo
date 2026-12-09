import unreal
path='/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou_Legacy'
o=unreal.load_object(None,path)
print('LEGACY',o)
if o:
    print('DELETED',unreal.EditorAssetLibrary.delete_asset(path))
