import unreal
from pathlib import Path
sk=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_Skeleton')
lines=['SK '+str(sk), 'DIR '+str([x for x in dir(sk) if not x.startswith('_')])]
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
lines.append('MESH DIR '+str([x for x in dir(mesh) if not x.startswith('_')]))
lines.append('FACTORY PROPS')
f=unreal.PhysicsAssetFactory()
for n in ['preview_skeletal_mesh','skeletal_mesh','physics_asset','create_physics_asset']:
 try: lines.append(n+'='+str(f.get_editor_property(n)))
 except Exception as e: lines.append(n+' ERR '+repr(e))
# try skeleton bone tree properties
for n in ['bone_tree','bone_tree_type','preview_mesh']:
 try: lines.append('sk.'+n+'='+str(sk.get_editor_property(n)))
 except Exception as e: lines.append('sk.'+n+' ERR '+repr(e))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisSkeletonApi.txt').write_text('\n'.join(lines),encoding='utf-8')
print('SK_API_DONE')
