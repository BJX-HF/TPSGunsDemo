import unreal
from pathlib import Path
base='/Game/Characters/Siris_Youyou/Mesh'
lines=[]
for p in unreal.EditorAssetLibrary.list_assets(base,recursive=False,include_folder=False):
 o=unreal.load_object(None,p)
 lines.append(f'{p} class={o.get_class().get_name() if o else None}')
 if isinstance(o,unreal.SkeletalMesh):
  sk=o.get_editor_property('skeleton')
  lines.append('  skeleton='+str(sk))
  lines.append('  materials='+str(o.get_editor_property('materials')))
  lines.append('  physics='+str(o.get_editor_property('physics_asset')))
Path(r'D:\TPSGunsDemo\TPSGunsDemo\Saved\SirisMeshProbe.txt').write_text('\n'.join(lines),encoding='utf-8')
print('MESH_PROBE_DONE')
