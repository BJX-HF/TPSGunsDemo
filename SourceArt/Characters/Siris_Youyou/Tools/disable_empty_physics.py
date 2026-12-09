import unreal
from pathlib import Path

mesh_path = '/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou'
mesh = unreal.load_object(None, mesh_path)
lines = [f'MESH={mesh}']
if not mesh:
    raise RuntimeError('SK_Siris_Youyou was not found')
old = mesh.get_editor_property('physics_asset')
lines.append(f'OLD_PHYSICS={old}')
mesh.set_editor_property('physics_asset', None)
new = mesh.get_editor_property('physics_asset')
lines.append(f'NEW_PHYSICS={new}')
unreal.EditorAssetLibrary.save_asset(mesh_path)
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\SirisPhysicsFix.txt').write_text('\n'.join(lines), encoding='utf-8')
print('SIRIS_EMPTY_PHYSICS_DISABLED')
