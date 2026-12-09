import unreal
from pathlib import Path
classes=['IKRigController','IKRetargeterController','IKRetargetBatchOperation','IKRetargetBatchOperationInputs','AnimBlueprintFactory','IKRigDefinitionFactory','IKRetargetFactory','PhysicsAssetFactory','AnimBlueprint']
lines=[]
for n in classes:
 c=getattr(unreal,n,None); lines.append('CLASS '+n)
 if c: lines.append('DIR '+str([x for x in dir(c) if not x.startswith('_')]))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisApiDir.txt').write_text('\n'.join(lines),encoding='utf-8')
print('API_DIR_DONE')
