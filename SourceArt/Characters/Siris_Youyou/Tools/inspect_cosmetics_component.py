import unreal
from pathlib import Path

paths=['/Game/Characters/Cosmetics/B_MannequinPawnCosmetics','/Game/Characters/Cosmetics/B_CharacterSelection']
lines=[]
for path in paths:
    bp=unreal.load_object(None,path)
    lines.append(f'BP {path} {bp}')
    if not bp: continue
    cdo=unreal.get_default_object(bp.generated_class())
    lines.append(f'CDO {cdo} CLASS={cdo.get_class().get_name()}')
    lines.append('DIR '+str([x for x in dir(cdo) if not x.startswith('_')]))
    for name in ['body_meshes','forced_physics_asset','character_part_list','character_part','part_class','part','entries','cheat_cosmetic_character_parts','character_parts']:
        try:
            lines.append(f'{name}={cdo.get_editor_property(name)}')
        except Exception as exc:
            lines.append(f'{name} ERR {exc!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\CosmeticsComponentInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('COSMETICS_COMPONENT_INSPECTION_WRITTEN')
