import unreal
from pathlib import Path
lines=[]
for path in ['/ShooterCore/Experiences/LAS_ShooterGame_StandardComponents','/ShooterCore/Experiences/LAS_ShooterGame_SharedInput','/ShooterCore/Experiences/LAS_ShooterGame_StandardHUD']:
 bp=unreal.load_object(None,path); lines.append(f'OBJ {path} {bp}')
 if not bp: continue
 cdo=bp
 for n in ['actions','Actions','action_sets','ActionSets']:
  try:
   v=cdo.get_editor_property(n); lines.append(f'{n}={v}')
   if isinstance(v,(list,tuple)):
    for i,item in enumerate(v): lines.append(f' ITEM {i} {item} CLASS={item.get_class().get_name() if hasattr(item,"get_class") else type(item)}')
  except Exception as e: lines.append(f'{n} ERR {e!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\ActionSetInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('ACTION_SET_INSPECTION_DONE')
