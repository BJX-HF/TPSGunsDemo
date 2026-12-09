import unreal
from pathlib import Path
lines=[]
for path in ['/ShooterCore/Experiences/B_ShooterGame_Perf','/ShooterCore/Experiences/B_ShooterGame_Elimination']:
 bp=unreal.load_object(None,path); lines.append(f'BP {path} {bp}')
 if not bp: continue
 lines.append('PARENT '+str(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp)))
 cdo=unreal.get_default_object(bp.generated_class()); lines.append(f'CDO {cdo} CLASS={cdo.get_class().get_name()}')
 lines.append('DIR '+str([x for x in dir(cdo) if not x.startswith('_')]))
 for name in ['default_pawn_data','game_features_to_enable','action_sets','actions','experience_actions']:
  try:
   v=cdo.get_editor_property(name); lines.append(f'{name}={v}')
   if isinstance(v,(list,tuple)):
    for i,item in enumerate(v):
     lines.append(f' ITEM {i} {item} CLASS={item.get_class().get_name() if hasattr(item,"get_class") else type(item)}')
     if hasattr(item,'get_editor_property'):
      for p in ['action','actions','component_class','component_classes','feature_plugin','experience','pawn_data']:
       try:
        x=item.get_editor_property(p)
        if x is not None and str(x) not in ('None','', '[]'): lines.append(f'  {p}={x}')
       except: pass
  except Exception as e: lines.append(f'{name} ERR {e!r}')
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\ExperienceCDOInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('EXPERIENCE_CDO_INSPECTION_WRITTEN')
