import unreal
from pathlib import Path
sk=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_Skeleton')
b=sk.get_editor_property('bone_tree')
lines=['len '+str(len(b))]
for i,x in enumerate(b[:15]):
 lines.append(f'{i} type={type(x)} str={x} dir={dir(x)}')
 try: lines.append(' name='+str(x.get_editor_property('name')))
 except Exception as e: lines.append(' nameerr='+repr(e))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisBonesProbe.txt').write_text('\n'.join(lines),encoding='utf-8')
print('BONES_PROBE_DONE')
