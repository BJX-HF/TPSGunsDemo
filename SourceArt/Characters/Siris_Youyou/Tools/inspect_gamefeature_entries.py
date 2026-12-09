import unreal
from pathlib import Path
o=unreal.load_object(None,'/ShooterCore/Experiences/B_ShooterGame_Perf.Default__B_ShooterGame_Perf_C:GameFeatureAction_AddComponents_0')
lines=[]
entries=o.get_editor_property('ComponentList')
for i,e in enumerate(entries):
 lines.append(f'ENTRY {i} {e} DIR={[x for x in dir(e) if not x.startswith("_")]}')
 for n in ['actor_class','ActorClass','component_class','ComponentClass','b_client_component','bClientComponent','b_server_component','bServerComponent','addition_flags','AdditionFlags']:
  try: lines.append(f' {n}={e.get_editor_property(n)}')
  except Exception as ex: lines.append(f' {n} ERR {ex!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\GameFeatureEntriesInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('GAMEFEATURE_ENTRIES_INSPECTION_DONE')
