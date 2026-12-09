import unreal
from pathlib import Path
bp=unreal.load_object(None,'/Game/Characters/Cosmetics/B_CharacterSelection')
graphs=unreal.BlueprintEditorLibrary.list_graphs(bp)
lines=[]
for g in graphs:
 lines.append('GRAPH DIR '+str([x for x in dir(g) if not x.startswith('_')]))
 for n in ['nodes','get_nodes','get_all_nodes','schema','graph_type']:
  try: lines.append(f'{n}={getattr(g,n)}')
  except Exception as e: lines.append(f'{n} ERR {e!r}')
  try:
   v=g.get_editor_property(n); lines.append(f'PROP {n}={v}')
  except Exception as e: pass
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\GraphApi2.txt').write_text('\n'.join(lines),encoding='utf-8')
print('GRAPH_API2_DONE')
