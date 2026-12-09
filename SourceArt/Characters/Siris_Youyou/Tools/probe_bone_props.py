import unreal
from pathlib import Path
sk=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_Skeleton')
x=sk.get_editor_property('bone_tree')[0]
lines=[]
for p in ['Name','name','ParentIndex','parent_index','Depth','depth','Children','children']:
 try: lines.append(p+'='+str(x.get_editor_property(p)))
 except Exception as e: lines.append(p+' ERR='+repr(e))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisBonePropNames.txt').write_text('\n'.join(lines),encoding='utf-8')
print('BONEPROPS_DONE')
