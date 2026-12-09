import unreal
print('ASSET_RENAME_DOC',unreal.AssetRenameData.__doc__)
try: print('ASSET_RENAME_DIR',[x for x in dir(unreal.AssetRenameData) if not x.startswith('_')])
except Exception as e: print('DIR_ERR',repr(e))
