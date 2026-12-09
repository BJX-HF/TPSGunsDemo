import unreal
from pathlib import Path
lines=[]
for path in ['/Game/Characters/Cosmetics/B_Manny','/Game/Characters/Cosmetics/B_Quinn','/Game/Characters/Cosmetics/B_TinplateUE4']:
 bp=unreal.load_object(None,path); lines.append(f'BP {path} {bp}')
 if not bp: continue
 cdo=unreal.get_default_object(bp.generated_class()); lines.append(f'CDO {cdo} CLASS={cdo.get_class().get_name()}')
 for comp in cdo.get_components_by_class(unreal.ActorComponent):
  lines.append(f'COMP {comp.get_name()} CLASS={comp.get_class().get_name()}')
  for prop in ['skeletal_mesh','anim_class','materials','relative_location','relative_rotation','relative_scale3d','component_tags','tags','b_has_blueprint_created_components']:
   try:
    v=comp.get_editor_property(prop)
    if v is not None and str(v) not in ('None','', '[]'): lines.append(f'  {prop}={v}')
   except: pass
Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\MannyCDOInspection.txt').write_text('\n'.join(lines),encoding='utf-8')
print('MANNY_CDO_INSPECTION_WRITTEN')
