import unreal
from pathlib import Path
sk=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_Skeleton')
x=sk.get_editor_property('bone_tree')[0]
lines=[]
for fn in ['export_text','to_tuple','to_dict']:
 try: lines.append(fn+'='+str(getattr(x,fn)()))
 except Exception as e: lines.append(fn+' ERR '+repr(e))
lines.append('repr='+repr(x)); lines.append('str='+str(x))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\BoneExport.txt').write_text('\n'.join(lines),encoding='utf-8')
print('BONE_EXPORT_DONE')
