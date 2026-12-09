import unreal
from pathlib import Path
sk=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_Skeleton')
b=sk.get_editor_property('bone_tree')
lines=[]
for i,x in enumerate(b[:20]):
 try: lines.append(f'{i} tuple={x.to_tuple()} dict={x.to_dict()}')
 except Exception as e: lines.append(f'{i} ERR {e}')
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisBonesTuple.txt').write_text('\n'.join(lines),encoding='utf-8')
print('BONES_TUPLE_DONE')
