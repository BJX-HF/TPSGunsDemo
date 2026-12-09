import unreal
from pathlib import Path
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
sub=unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
lines=[]
for bone in ['root','Root','センター','全ての親']:
 try: lines.append(bone+' parent '+str(sub.get_bone_parent(mesh,bone))+' children '+str(sub.get_bone_children(mesh,bone)))
 except Exception as e: lines.append(bone+' ERR '+repr(e))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisBoneNamesTry.txt').write_text('\n'.join(lines),encoding='utf-8')
print('BONE_NAMES_TRY_DONE')
