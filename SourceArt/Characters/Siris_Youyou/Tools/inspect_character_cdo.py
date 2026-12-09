import unreal
from pathlib import Path
out=Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\CharacterCDOInspection.txt')
lines=[]
def p(x):lines.append(str(x))
for path in ['/ShooterCore/Game/B_Hero_ShooterMannequin','/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou']:
 bp=unreal.load_object(None,path); p(f'BP {path} {bp}')
 if not bp:continue
 gc=bp.generated_class(); cdo=unreal.get_default_object(gc); p(f'CLASS {gc} CDO {cdo}')
 p('PARENT '+str(unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp)))
 for comp in cdo.get_components_by_class(unreal.SkeletalMeshComponent):
  try:
   mesh=comp.get_editor_property('skeletal_mesh'); anim=comp.get_editor_property('anim_class'); p(f'COMP {comp.get_name()} class={comp.get_class().get_name()} mesh={mesh} anim={anim}')
  except Exception as e:p(f'COMP_ERR {e!r}')
out.write_text('\n'.join(lines),encoding='utf-8');print('CHARACTER_CDO_INSPECTION_WRITTEN')
