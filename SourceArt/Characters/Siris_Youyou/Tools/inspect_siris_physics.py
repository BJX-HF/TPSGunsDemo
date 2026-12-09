import unreal
from pathlib import Path
out=Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\SirisPhysicsInspection.txt')
lines=[]
mesh=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
pa=unreal.load_object(None,'/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_PhysicsAsset')
lines.append(f'MESH_PHYS {mesh.get_editor_property("physics_asset") if mesh else None}')
lines.append(f'PA {pa}')
if pa:
 for prop in ['body_setups','constraint_setup','skeletal_body_setups','bounds_bodies']:
  try: lines.append(f'{prop}={pa.get_editor_property(prop)}')
  except Exception as e: lines.append(f'{prop} ERR {e!r}')
 try:
  for b in pa.get_editor_property('body_setups'):
   lines.append(f'BODY {b} bone={b.get_editor_property("bone_name")} shapes={b.get_editor_property("agg_geom")}')
 except Exception as e: lines.append(f'BODY_ERR {e!r}')
out.write_text('\n'.join(lines),encoding='utf-8');print('PHYS_INSPECTION_WRITTEN')
