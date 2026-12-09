import unreal
from pathlib import Path
lines=[]
paths=['/ShooterCore/Experiences/B_ShooterGame_Perf','/ShooterCore/Experiences/B_ShooterGame_Elimination','/ShooterCore/Game/HeroData_ShooterGame']
for path in paths:
 o=unreal.load_object(None,path); lines.append(f'OBJ {path} {o} CLASS={o.get_class().get_name() if o else None}')
 if not o: continue
 for name in ['default_pawn_data','game_features_to_enable','action_sets','actions','pawn_class','input_config','default_camera_mode']:
  try:
   value=o.get_editor_property(name); lines.append(f' {name}={value}')
  except: pass
   # inspect nested list objects
  try:
   if isinstance(value,(list,tuple)):
    for i,item in enumerate(value):
     lines.append(f'  ITEM {i} {item} CLASS={item.get_class().get_name() if hasattr(item,"get_class") else type(item)}')
     if hasattr(item,'get_editor_property'):
      for p in ['actions','action','component_class','component_classes','pawn_data','pawn_class','character_part','part_class','class_to_spawn','experience']:
       try:
        v=item.get_editor_property(p)
        if v is not None and str(v) not in ('None','', '[]'): lines.append(f'   {p}={v}')
       except: pass
  except: pass
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\ExperienceActionsInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('EXPERIENCE_ACTIONS_INSPECTION_WRITTEN')
