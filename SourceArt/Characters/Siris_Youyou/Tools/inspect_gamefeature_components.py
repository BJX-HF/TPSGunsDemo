import unreal
from pathlib import Path
lines=[]
paths=['/ShooterCore/Experiences/B_ShooterGame_Perf.Default__B_ShooterGame_Perf_C:GameFeatureAction_AddComponents_0','/ShooterCore/Experiences/LAS_ShooterGame_StandardComponents.Default__LAS_ShooterGame_StandardComponents_C']
for path in paths:
 o=unreal.load_object(None,path); lines.append(f'OBJ {path} {o} CLASS={o.get_class().get_name() if o else None}')
 if not o: continue
 lines.append('DIR '+str([x for x in dir(o) if not x.startswith('_')]))
 for name in ['component_list','components','entries','component_class','actor_class','receiver_class','component_classes','class_to_add']:
  try:
   v=o.get_editor_property(name); lines.append(f'{name}={v}')
   if isinstance(v,(list,tuple)):
    for i,item in enumerate(v):
     lines.append(f' ITEM {i} {item} CLASS={item.get_class().get_name() if hasattr(item,"get_class") else type(item)}')
     if hasattr(item,'get_editor_property'):
      for p in ['component_class','component_classes','actor_class','receiver_class','class_to_add','component_name','net_execution_mode','actor_class_to_spawn']:
       try:
        x=item.get_editor_property(p)
        if x is not None and str(x) not in ('None','', '[]'): lines.append(f'  {p}={x}')
       except: pass
  except Exception as e: lines.append(f'{name} ERR {e!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\GameFeatureComponentInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('GAMEFEATURE_COMPONENT_INSPECTION_WRITTEN')
