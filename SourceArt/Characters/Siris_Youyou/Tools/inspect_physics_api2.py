import unreal
from pathlib import Path
lines=[]
for c in [unreal.PhysicsAsset,unreal.PhysicsAssetFactory,unreal.SkeletalMeshEditorSubsystem]:
 lines.append('CLASS '+c.__name__)
 lines.append(str([x for x in dir(c) if not x.startswith('_')]))
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\PhysicsApi2.txt').write_text('\n'.join(lines),encoding='utf-8')
print('PHYS_API2_WRITTEN')
