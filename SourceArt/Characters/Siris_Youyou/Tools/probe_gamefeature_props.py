import unreal
from pathlib import Path
o=unreal.load_object(None,'/ShooterCore/Experiences/B_ShooterGame_Perf.Default__B_ShooterGame_Perf_C:GameFeatureAction_AddComponents_0')
lines=[str(o),str([x for x in dir(o) if not x.startswith('_')])]
for name in ['component_list','ComponentList','componentList','component_entries','entries','Components','components']:
 try: lines.append(f'{name}={o.get_editor_property(name)}')
 except Exception as e: lines.append(f'{name} ERR {e!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\GameFeaturePropProbe.txt').write_text('\n'.join(lines),encoding='utf-8')
print('GAMEFEATURE_PROP_PROBE_DONE')
