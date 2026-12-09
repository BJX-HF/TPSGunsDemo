import unreal
from pathlib import Path

pa = unreal.load_object(None, '/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou_PhysicsAsset')
mesh = unreal.load_object(None, '/Game/Characters/Siris_Youyou/Mesh/SK_Siris_Youyou')
lines = [f'PA={pa}', f'MESH={mesh}']
if pa:
    for name in [
        'get_body_setups', 'GetBodySetups', 'get_all_body_setups',
        'get_skeletal_body_setups', 'get_bounds_bodies', 'get_constraint_setups',
        'get_constraints', 'get_root_body_index', 'get_preview_mesh',
    ]:
        try:
            value = pa.call_method(name)
            lines.append(f'CALL {name} => {value!r}')
            if isinstance(value, (list, tuple)):
                for i, item in enumerate(value):
                    lines.append(f'  ITEM {i} {item!r}')
        except Exception as exc:
            lines.append(f'CALL {name} ERR {exc!r}')
    for obj_name, obj in [('PA', pa), ('MESH', mesh)]:
        try:
            lines.append(f'DIR {obj_name} {[x for x in dir(obj) if not x.startswith("_")]}')
        except Exception as exc:
            lines.append(f'DIR {obj_name} ERR {exc!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\PhysicsRuntimeProbe.txt').write_text('\n'.join(lines), encoding='utf-8')
print('PHYSICS_RUNTIME_PROBE_WRITTEN')
