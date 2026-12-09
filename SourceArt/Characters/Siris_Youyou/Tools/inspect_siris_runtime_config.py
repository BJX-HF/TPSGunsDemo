import unreal
from pathlib import Path
out=Path(r'D:\\TPSGunsDemo\\TPSGunsDemo\\Saved\\SirisRuntimeConfig.txt')
lines=[]
def p(x): lines.append(str(x))
for path in ['/Game/Characters/Siris_Youyou/Blueprints/BP_Siris_Youyou','/ShooterCore/Game/B_Hero_ShooterMannequin','/Game/Characters/Heroes/B_Hero_Default']:
 bp=unreal.load_object(None,path); p(f'BP {path} {bp}')
 if not bp: continue
 p(f'PARENT {unreal.BlueprintEditorLibrary.get_blueprint_parent_class(bp)}')
 gc=bp.generated_class(); cdo=unreal.get_default_object(gc); p(f'CDO {cdo}')
 for comp in cdo.get_components_by_class(unreal.SkeletalMeshComponent):
  try:
   mesh=comp.get_editor_property('skeletal_mesh'); anim=comp.get_editor_property('anim_class')
   p(f'COMP {comp.get_name()} mesh={mesh.get_path_name() if mesh else None} anim={anim.get_path_name() if anim else None}')
  except Exception as e:p(f'COMP_ERR {e!r}')
 try: p('CDO_DIR '+str([x for x in dir(cdo) if any(k in x.lower() for k in ['mesh','cosmetic','character','construction'])]))
 except: pass
hero=unreal.load_object(None,'/ShooterCore/Game/HeroData_ShooterGame')
p(f'HERO_PAWN {hero.get_editor_property("pawn_class") if hero else None}')
out.write_text('\n'.join(lines),encoding='utf-8'); print('SIRIS_RUNTIME_CONFIG_WRITTEN')
