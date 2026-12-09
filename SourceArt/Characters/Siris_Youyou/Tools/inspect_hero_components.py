import unreal
from pathlib import Path

out = Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\HeroComponentsInspection.txt')
lines = []
for path in ['/ShooterCore/Game/B_Hero_ShooterMannequin', '/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou']:
    bp = unreal.load_object(None, path)
    lines.append(f'BP {path} {bp}')
    if not bp:
        continue
    cdo = unreal.get_default_object(bp.generated_class())
    comps = cdo.get_components_by_class(unreal.ActorComponent)
    lines.append(f'COMPONENT_COUNT {len(comps)}')
    for comp in comps:
        lines.append(f'COMP {comp.get_name()} CLASS {comp.get_class().get_name()}')
        try:
            names = comp.get_editor_property_names()
        except Exception as exc:
            lines.append(f'  NAMES_ERR {exc!r}')
            continue
        for name in names:
            try:
                value = comp.get_editor_property(name)
                if value is not None and str(value) not in ('None', '', '[]'):
                    lines.append(f'  {name}={value}')
            except Exception as exc:
                pass
out.write_text('\n'.join(lines), encoding='utf-8')
print('HERO_COMPONENTS_INSPECTION_WRITTEN')
