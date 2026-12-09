import unreal
from pathlib import Path
lines=[]
for path in ['/Game/Characters/Cosmetics/B_MannequinPawnCosmetics','/Game/Characters/Cosmetics/B_Manny','/Game/Characters/Cosmetics/B_CharacterSelection']:
 lines.append(f'TARGET {path}')
 for recursive in [False, True]:
  try: lines.append(f' RECURSIVE={recursive} {unreal.EditorAssetLibrary.find_package_referencers_for_asset(path, recursive)}')
  except Exception as e: lines.append(f' ERR {e!r}')
for root in ['/ShooterCore','/Game']:
 lines.append(f'ROOT {root}')
 try:
  for path in unreal.EditorAssetLibrary.list_assets(root, True, False):
   if any(x in path for x in ['Experience','Action','Cosmetic','CharacterSelection']):
    obj=unreal.load_object(None,path)
    if obj and 'GameFeatureAction' in obj.get_class().get_name(): lines.append(f' ACTION {path} class={obj.get_class().get_name()}')
 except Exception as e: lines.append(f'ROOT_ERR {e!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\CosmeticReferencers.txt').write_text('\n'.join(lines),encoding='utf-8')
print('COSMETIC_REFERENCERS_WRITTEN')
