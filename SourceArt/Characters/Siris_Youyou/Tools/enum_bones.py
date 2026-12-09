import unreal
from pathlib import Path
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
sub=unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
seen=set(); q=['全ての親']; lines=[]
while q:
 b=q.pop(0)
 if b in seen: continue
 seen.add(b); lines.append(b)
 try: ch=list(sub.get_bone_children(mesh,b)); q.extend([str(x) for x in ch])
 except: pass
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisBoneNames.txt').write_text('\n'.join(lines),encoding='utf-8')
print('ENUM_BONES_DONE',len(lines))
